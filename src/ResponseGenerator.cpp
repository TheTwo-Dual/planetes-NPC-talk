#include "ResponseGenerator.h"

#include "IntentClassifier.h"
#include "JsonReply.h"
#include "Persona.h"
#include "StateParser.h"

#include <cstdint>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>

ResponseGenerator::ResponseGenerator() : ResponseGenerator(std::random_device{}()) {}

ResponseGenerator::ResponseGenerator(unsigned int seed)
    : rng_(seed),
      engine_(nullptr),
      intentEngine_(nullptr),
      cache_(nullptr),
      memoryBank_(nullptr),
      promptBuilder_(),
      validator_(nullptr),
      persona_(nullptr),
      warningStream_(&std::cerr),
      pipelineStream_(nullptr),
      gameContextTarget_(nullptr),
      autoMemoryWriteback_(false),
      flags_() {
    initTemplates();
}

ResponseGenerator::ResponseGenerator(unsigned int seed, ILlmEngine* engine, const PromptBuilder& promptBuilder)
    : rng_(seed),
      engine_(engine),
      intentEngine_(nullptr),
      cache_(nullptr),
      memoryBank_(nullptr),
      promptBuilder_(promptBuilder),
      validator_(nullptr),
      persona_(nullptr),
      warningStream_(&std::cerr),
      pipelineStream_(nullptr),
      gameContextTarget_(nullptr),
      autoMemoryWriteback_(false),
      flags_(promptBuilder_.flags()) {
    initTemplates();
}

void ResponseGenerator::initTemplates() {
    knowledgeTemplates_ = {
        "关于{主题}，我了解到：{知识}",
        "根据资料，{主题}相关信息是：{知识}",
        "我找到了这条内容：{知识}"
    };
    defaultReplies_ = {
        "我不太明白，请再说详细一些。",
        "这个问题我暂时没有相关资料。",
        "能换个说法再问一次吗？",
        "我还在学习中，换个话题试试吧。"
    };
}

std::string ResponseGenerator::generate(const std::string& userInput,
                                        const std::string& knowledge) const {
    (void)userInput;
    const std::string cleaned = sanitizeTemplateText(knowledge);
    if (cleaned.empty()) {
        if (defaultReplies_.empty()) {
            throw std::logic_error("default reply list is empty");
        }
        // 无资料：只走固定兜底话术，绝不出现“根据资料”。
        return pick(defaultReplies_);
    }
    // 单段回退：只取最高分那一条资料，禁止循环拼接导致回退文本无限增长。
    return "（我暂时想不起来了）根据资料，" + cleaned;
}

std::string ResponseGenerator::sanitizeTemplateText(const std::string& text) {
    const std::vector<std::string> chars = Tokenizer::splitUtf8Chars(text);
    if (chars.empty()) {
        return std::string();
    }
    const std::size_t kMaxChars = 200;
    std::string out;
    std::size_t used = 0;
    std::size_t run = 0;
    std::string prev;
    for (std::size_t i = 0; i < chars.size() && used < kMaxChars; ++i) {
        const std::string& ch = chars[i];
        if (ch == prev) {
            ++run;
            // 连续 3 个以上相同字才折叠，保留“天天”这类正常叠字。
            if (run >= 3) {
                continue;
            }
        } else {
            run = 1;
            prev = ch;
        }
        out += ch;
        ++used;
    }
    return out;
}

ResponseGenerator::GenerateResult ResponseGenerator::generateWithContext(
    const std::string& userInput, const std::vector<KnowledgeBase::Hit>& hits) const {
    return generateWithContext(userInput, hits, nullptr, nullptr, std::string());
}

ResponseGenerator::GenerateResult ResponseGenerator::generateWithContext(
    const std::string& userInput, const std::vector<KnowledgeBase::Hit>& hits,
    const UserProfile* profile, const DialogueMemory* memory,
    const std::string& emotion) const {
    return generateWithContext(userInput, hits, profile, memory, emotion,
                               ILlmEngine::TokenCallback());
}

ResponseGenerator::GenerateResult ResponseGenerator::generateWithContext(
    const std::string& userInput, const std::vector<KnowledgeBase::Hit>& hits,
    const UserProfile* profile, const DialogueMemory* memory,
    const std::string& emotion, ILlmEngine::TokenCallback onToken) const {
    // The dialogue pipeline is fixed by design; the model never chooses the
    // order. Each step below is labelled with its PipelineStep::Stage so the
    // runtime trace is easy to audit.
    GenerateResult result;
    result.usedMemoryTool = false;
    result.usedActionTool = false;
    result.usedQuestTool = false;
    result.refusedTalk = false;
    result.securityBlocked = false;
    result.emoteAction.clear();
    result.emoteDialogue.clear();
    result.displayText.clear();
    result.jsonParsed = false;
    result.jsonError.clear();
    result.canonicalJson.clear();
    result.npcEmotion.clear();
    const std::string knowledge = hits.empty() ? std::string() : hits.front().sentence;
    const std::string cacheKey = cacheKeyFor(userInput, hits, memory);
    const Persona* persona = persona_ != nullptr ? persona_ : promptBuilder_.persona();
    const std::string personaName = persona != nullptr ? persona->name() : std::string();

    // The cache check runs before step 3. Re-check before serving a cached
    // response so a cache file can never bypass the hard security filter.
    auto blockUnsafeInput = [&]() {
        if (!flags_.enableSecurity || validator_ == nullptr) {
            return false;
        }
        if (!validator_->checkSecurity(userInput).blocked) {
            return false;
        }
        result.text = InputValidator::securityRefusal(personaName);
        result.mode = GenerateMode::SecurityBlocked;
        result.securityBlocked = true;
        result.displayText = result.text;
        return true;
    };

    // ---- Step 1/10 输入验证（InputValidator）--------------------------------
    emitPipelineStep(PipelineStep::InputValidation);
    if (validator_ != nullptr) {
        const InputValidator::ValidationResult checked = validator_->validate(userInput);
        if (!checked.isValid) {
            result.fallbackReason =
                "输入未通过校验，已回退到模板模式：" + checked.errorMessage;
            warnFallback(result.fallbackReason);
            result.text = generate(userInput, knowledge);
            result.mode = GenerateMode::FallbackTemplate;
            applyEmote(&result);
            emitStream(result.text, onToken);
            return result;
        }
    }

    // ---- Step 2/10 缓存检查（IntelligentCache）-----------------------------
    emitPipelineStep(PipelineStep::CacheCheck);
    if (flags_.enableCache && cache_ != nullptr) {
        const IntelligentCache::LookupResult cached = cache_->lookup(cacheKey);
        if (cached.hit) {
            if (blockUnsafeInput()) {
                return result;
            }
            result.mode = GenerateMode::Cache;
            bool parsed = false;
            result.rawModelText = cached.value;
            if (flags_.enableJsonOutput) {
                parsed = applyJsonReply(cached.value, &result);
            }
            if (!parsed) {
                result.text = postProcess(cached.value);
                if (result.text.empty()) {
                    result.text = "（沉默了一下）";
                }
                applyEmote(&result);
            }
            applyNaturalEnd(result.text);
            emitMemoryWriteback(result, emotion, userInput);
            return result;
        }
    }

    // ---- Step 3/10 越狱检测（黑名单硬拦截）--------------------------------
    emitPipelineStep(PipelineStep::JailbreakCheck);
    if (blockUnsafeInput()) {
        return result;
    }

    // ---- Step 4/10 加载 Persona（含 GameContext 应用）--------------------
    emitPipelineStep(PipelineStep::LoadPersona);
    if (persona_ != nullptr && !gameContext().empty()) {
        persona_->applyGameContext(gameContext());
    }
    if (persona != nullptr && persona->refusesTalk()) {
        result.text = Persona::talkRefusedReply(personaName);
        result.mode = GenerateMode::TalkRefused;
        result.refusedTalk = true;
        result.displayText = result.text;
        return result;
    }

    // ---- Step 5/10 知识库检索（世界常识 + 角色独立）-----------------------
    emitPipelineStep(PipelineStep::KnowledgeRetrieval);

    // ---- Step 6/10 记忆检索（Hot/Warm/Cold 分层）--------------------------
    emitPipelineStep(PipelineStep::MemoryRetrieval);

    // 17.2 阶段一：意图识别（不进入流水线步骤、不向玩家流式输出）。
    std::string recalledForPrompt;
    std::string toolResults;
    ILlmEngine* intentEng = resolveIntentEngine();
    if (flags_.enableFunctionCall && intentEng != nullptr && intentEng->isReady()) {
        IntentClassifier classifier(intentEng);
        const IntentClassifier::Result intent = classifier.classify(userInput);
        if (intent.found && !intent.argument.empty()) {
            if (intent.kind == IntentClassifier::Kind::SearchMemory) {
                if (flags_.enableMemoryBank && memoryBank_ != nullptr) {
                    result.usedMemoryTool = true;
                    result.toolQuery = intent.argument;
                    if (warningStream_ != nullptr) {
                        (*warningStream_) << "[工具触发] 正在检索记忆: "
                                          << intent.argument << std::endl;
                    }
                    const std::vector<MemoryBank::Hit> recalled =
                        memoryBank_->search(intent.argument, 3);
                    result.recalledMemories = memoryBank_->formatHits(recalled);
                    const std::string coldRecall =
                        memoryBank_->formatColdRecall(intent.argument);
                    recalledForPrompt =
                        coldRecall.empty() ? std::string("search_memory") : coldRecall;
                    toolResults = result.recalledMemories.empty()
                                      ? std::string("未找到相关记忆")
                                      : result.recalledMemories;
                }
            } else if (intent.kind == IntentClassifier::Kind::AddItem) {
                result.usedActionTool = true;
                result.actionItem = intent.argument;
                if (warningStream_ != nullptr) {
                    (*warningStream_) << "[动作触发] 当前对话对象获得了: "
                                      << intent.argument << std::endl;
                }
                if (flags_.enableMemoryBank && memoryBank_ != nullptr) {
                    MemoryFacts::Fact item;
                    item.subject = "player";
                    item.predicate = "item";
                    item.object = intent.argument;
                    item.text = "玩家给了你" + intent.argument + "。";
                    item.source = "witnessed";
                    item.confidence = 0.95;
                    item.importance = 0.8;
                    item.gameTime = gameContext().gameTime;
                    item.location = gameContext().npcLocation;
                    memoryBank_->addFact(item);
                }
                toolResults = "已给予物品：" + intent.argument;
            } else if (intent.kind == IntentClassifier::Kind::StartQuest) {
                result.usedQuestTool = true;
                result.questName = intent.argument;
                if (warningStream_ != nullptr) {
                    (*warningStream_) << "[任务触发] 开始任务: " << intent.argument
                                      << std::endl;
                }
                if (flags_.enableMemoryBank && memoryBank_ != nullptr) {
                    MemoryFacts::Fact quest;
                    quest.subject = "player";
                    quest.predicate = "quest";
                    quest.object = intent.argument;
                    quest.text = "玩家委托你：" + intent.argument + "。";
                    quest.source = "witnessed";
                    quest.confidence = 1.0;
                    quest.importance = 0.9;
                    quest.gameTime = gameContext().gameTime;
                    quest.location = gameContext().npcLocation;
                    memoryBank_->addFact(quest);
                    MemoryBank::MemoryEvent event;
                    event.text = "开始任务：" + intent.argument;
                    event.speakerId = "assistant";
                    event.eventType = "quest";
                    event.location = gameContext().npcLocation;
                    event.gameTime = gameContext().gameTime;
                    event.importance = 0.9;
                    memoryBank_->appendEvent(event);
                }
                toolResults = "已开始任务：" + intent.argument;
            }
        }
    }

    if (memoryBank_ != nullptr) {
        const std::string target = promptBuilder_.dialoguePartner().id.empty()
                                       ? "player"
                                       : promptBuilder_.dialoguePartner().id;
        memoryBank_->observeTurn(target, userInput);
    }

    // ---- Step 7/10 Prompt 拼装（PromptBuilder）---------------------------
    emitPipelineStep(PipelineStep::PromptAssembly);
    result.prompt = promptBuilder_.buildChatMl(
        userInput, hits, profile, memory, emotion, promptBuilder_.persona(),
        promptBuilder_.lorebook(), recalledForPrompt, toolResults);

    // ---- Step 8/10 LLM 生成（流式，仅角色自然语言）-----------------------
    emitPipelineStep(PipelineStep::LlmGeneration);
    if (engine_ == nullptr) {
        result.fallbackReason = "未配置 LLM 引擎，已回退到模板模式";
        warnFallback(result.fallbackReason);
        result.text = generate(userInput, knowledge);
        result.mode = GenerateMode::FallbackTemplate;
        applyEmote(&result);
        applyNaturalEnd(result.text);
        emitStream(result.text, onToken);
        emitMemoryWriteback(result, emotion, userInput);
        return result;
    }
    if (!engine_->isReady()) {
        const std::string engineError = engine_->lastError();
        result.fallbackReason = engineError.empty()
                                    ? "模型未就绪，已回退到模板模式"
                                    : "模型加载失败，已回退到模板模式：" + engineError;
        warnFallback(result.fallbackReason);
        result.text = generate(userInput, knowledge);
        result.mode = GenerateMode::FallbackTemplate;
        applyEmote(&result);
        applyNaturalEnd(result.text);
        emitStream(result.text, onToken);
        emitMemoryWriteback(result, emotion, userInput);
        return result;
    }

    try {
        const bool directStream =
            flags_.enableStreaming && !flags_.enableEmote && !flags_.enableJsonOutput;
        const char* debugPrompt = std::getenv("EDAI_DEBUG_PROMPT");
        if (debugPrompt != nullptr && debugPrompt[0] != '0') {
            std::cerr << "[LLM prompt]\n" << result.prompt << "\n[/LLM prompt]\n";
        }
        const std::string llmText = runEngine(
            result.prompt, directStream ? onToken : ILlmEngine::TokenCallback(),
            flags_.enableJsonOutput);
        result.rawModelText = llmText;
        if (llmText.empty()) {
            const std::string engineError = engine_->lastError();
            result.fallbackReason = engineError.empty()
                                        ? "模型推理返回空文本，已回退到模板模式"
                                        : "模型推理失败，已回退到模板模式：" + engineError;
            warnFallback(result.fallbackReason);
            result.text = generate(userInput, knowledge);
            result.mode = GenerateMode::FallbackTemplate;
            applyEmote(&result);
            applyNaturalEnd(result.text);
            emitStream(result.text, onToken);
            emitMemoryWriteback(result, emotion, userInput);
            return result;
        }

        // ---- Step 9/10 工具调用拦截（已在阶段二执行，此处只记账）---------
        emitPipelineStep(PipelineStep::ToolInterception);
        result.mode = GenerateMode::Llm;

        const char* debugRaw = std::getenv("EDAI_DEBUG_LLM_RAW");
        if (debugRaw != nullptr && debugRaw[0] != '0') {
            std::cerr << "[LLM raw] " << llmText << "\n";
        }

        if (flags_.enableJsonOutput) {
            if (!applyJsonReply(llmText, &result)) {
                // A malformed JSON reply is still usable as plain text; keep the
                // engine fallback warning channel clean for real failures.
                if (debugRaw != nullptr && debugRaw[0] != '0') {
                    std::cerr << "[JSON] parse failed: " << result.jsonError << "\n";
                }
                result.text = postProcess(llmText);
                if (result.text.empty()) {
                    result.text = "（沉默了一下）";
                }
                applyEmote(&result);
                applyNaturalEnd(result.text);
                if (flags_.enableCache && cache_ != nullptr) {
                    cache_->store(cacheKey, llmText);
                }
                emitStream(result.text, onToken);
                emitMemoryWriteback(result, emotion, userInput);
                return result;
            }
        } else {
            result.text = postProcess(llmText);
            if (result.text.empty()) {
                result.text = "（沉默了一下）";
            }
            applyEmote(&result);
        }

        applyNaturalEnd(result.text);
        if (flags_.enableCache && cache_ != nullptr) {
            cache_->store(cacheKey, llmText);
        }
        if (flags_.enableJsonOutput) {
            emitStream(result.displayText, onToken);
        } else if (!directStream) {
            emitStream(result.text, onToken);
        }
        emitMemoryWriteback(result, emotion, userInput);
        return result;
    } catch (const std::exception& ex) {
        result.fallbackReason = std::string("模型推理异常，已回退到模板模式：") + ex.what();
        warnFallback(result.fallbackReason);
        result.text = generate(userInput, knowledge);
        result.mode = GenerateMode::FallbackTemplate;
        applyEmote(&result);
        applyNaturalEnd(result.text);
        emitStream(result.text, onToken);
        emitMemoryWriteback(result, emotion, userInput);
        return result;
    }
}

std::string ResponseGenerator::extractTopic(const std::string& userInput) const {
    const std::vector<std::string> chars = Tokenizer::splitUtf8Chars(userInput);
    if (!chars.empty() && chars.size() <= 6) {
        bool allCjkOrAlnum = true;
        for (const std::string& ch : chars) {
            if (ch.empty()) {
                allCjkOrAlnum = false;
                break;
            }
            const unsigned char b0 = static_cast<unsigned char>(ch[0]);
            const bool asciiAlnum =
                (b0 >= '0' && b0 <= '9') ||
                (b0 >= 'A' && b0 <= 'Z') ||
                (b0 >= 'a' && b0 <= 'z');
            const bool cjk = (b0 & 0x80) != 0;
            if (!asciiAlnum && !cjk) {
                allCjkOrAlnum = false;
                break;
            }
        }
        if (allCjkOrAlnum) {
            return userInput;
        }
    }

    const Tokenizer::Result tokens = tokenizer_.tokenize(userInput);
    if (!tokens.bigrams.empty()) {
        return tokens.bigrams.front();
    }
    if (!tokens.unigrams.empty()) {
        return tokens.unigrams.front();
    }
    return userInput;
}

const std::vector<std::string>& ResponseGenerator::knowledgeTemplates() const {
    return knowledgeTemplates_;
}

const std::vector<std::string>& ResponseGenerator::defaultReplies() const {
    return defaultReplies_;
}

void ResponseGenerator::setEngine(ILlmEngine* engine) {
    engine_ = engine;
}

void ResponseGenerator::setIntentEngine(ILlmEngine* engine) {
    intentEngine_ = engine;
}

ILlmEngine* ResponseGenerator::intentEngine() const {
    return intentEngine_;
}

ILlmEngine* ResponseGenerator::resolveIntentEngine() const {
    if (intentEngine_ != nullptr) {
        return intentEngine_;
    }
    return engine_;
}

void ResponseGenerator::setCache(IntelligentCache* cache) {
    cache_ = cache;
}

void ResponseGenerator::setMemoryBank(MemoryBank* memoryBank) {
    memoryBank_ = memoryBank;
    promptBuilder_.setMemoryBank(memoryBank);
}

std::string ResponseGenerator::runEngine(const std::string& prompt,
                                         ILlmEngine::TokenCallback onToken,
                                         bool jsonMode) const {
    std::string llmText;
    engine_->generateStream(prompt, [&llmText, onToken](const std::string& piece) {
        llmText += piece;
        if (onToken) {
            onToken(piece);
        }
    }, jsonMode);
    return llmText;
}

std::string ResponseGenerator::postProcess(const std::string& text) const {
    const StateParser::Result parsed = StateParser::parse(text);
    if (parsed.found) {
        if (gameContextTarget_ != nullptr) {
            StateParser::mergeInto(parsed.context, gameContextTarget_);
            promptBuilder_.setGameContext(*gameContextTarget_);
            if (persona_ != nullptr) {
                persona_->applyGameContext(*gameContextTarget_);
            }
        }
        std::ostream& log = warningStream_ != nullptr ? *warningStream_ : std::cerr;
        log << "[状态栏] 已解析并回写 GameContext: "
            << parsed.context.describe() << std::endl;
    }
    return parsed.strippedText;
}

bool ResponseGenerator::applyJsonReply(const std::string& raw,
                                       GenerateResult* result) const {
    if (result == nullptr) {
        return false;
    }
    const JsonReply parsed = JsonReply::parse(raw);
    result->jsonParsed = parsed.ok;
    result->jsonError = parsed.error;
    if (!parsed.ok) {
        return false;
    }
    result->text = parsed.memoryText();
    result->emoteAction = parsed.action;
    result->emoteDialogue = parsed.dialogue;
    result->displayText = parsed.render(flags_.enableEmote);
    result->canonicalJson = parsed.toJson();
    result->npcEmotion = parsed.emotion;
    if (parsed.hasState && gameContextTarget_ != nullptr) {
        StateParser::mergeInto(parsed.state, gameContextTarget_);
        promptBuilder_.setGameContext(*gameContextTarget_);
        if (persona_ != nullptr) {
            persona_->applyGameContext(*gameContextTarget_);
        }
        std::ostream& log = warningStream_ != nullptr ? *warningStream_ : std::cerr;
        log << "[状态栏] 已解析并回写 GameContext: "
            << gameContextTarget_->describe() << std::endl;
    }
    return true;
}

std::string ResponseGenerator::cacheKeyFor(
    const std::string& userInput,
    const std::vector<KnowledgeBase::Hit>& hits,
    const DialogueMemory* memory) const {
    std::string normalizedInput = userInput;
    const std::string space = " \t\r\n";
    const std::size_t start = normalizedInput.find_first_not_of(space);
    if (start == std::string::npos) {
        normalizedInput.clear();
    } else {
        const std::size_t end = normalizedInput.find_last_not_of(space);
        normalizedInput = normalizedInput.substr(start, end - start + 1);
    }
    for (std::size_t i = 0; i < normalizedInput.size(); ++i) {
        if (normalizedInput[i] >= 'A' && normalizedInput[i] <= 'Z') {
            normalizedInput[i] = static_cast<char>(normalizedInput[i] - 'A' + 'a');
        }
    }

    std::ostringstream scope;
    scope << "input=" << normalizedInput
          << "|flags=" << flags_.describe()
          << "|ctx=" << gameContext().describe();
    const Persona* persona = persona_ != nullptr ? persona_ : promptBuilder_.persona();
    if (persona != nullptr) {
        const int willingness = persona->talkWillingness();
        const int bucket = willingness < 10
                               ? 0
                               : (willingness < 30 ? 1 : (willingness < 60 ? 2 : 3));
        scope << "|persona=" << persona->name()
              << "|willingness_bucket=" << bucket
              << "|affection=" << persona->affection()
              << "|state=" << persona->currentState();
    }
    if (memoryBank_ != nullptr) {
        scope << "|memory_role=" << memoryBank_->role()
              << "|memory_rev=" << memoryBank_->revision();
    }
    if (memory != nullptr) {
        const std::vector<ChatMessage> recent = memory->recent();
        scope << "|recent=";
        for (std::size_t i = 0; i < recent.size(); ++i) {
            scope << recent[i].role << ':' << recent[i].content << ';';
        }
    }
    const Entity& partner = promptBuilder_.dialoguePartner();
    scope << "|partner=" << partner.id << ":" << partner.name << ":"
          << partner.appearanceID;
    const std::size_t hitLimit = hits.size() < 3 ? hits.size() : 3;
    for (std::size_t i = 0; i < hitLimit; ++i) {
        scope << "|hit" << i << "=" << hits[i].sentence << ":" << hits[i].score;
    }

    const std::string text = scope.str();
    std::uint64_t hash = 1469598103934665603ULL;
    for (std::size_t i = 0; i < text.size(); ++i) {
        hash ^= static_cast<unsigned char>(text[i]);
        hash *= 1099511628211ULL;
    }
    std::ostringstream key;
    key << "v2:" << std::hex << hash;
    return key.str();
}

void ResponseGenerator::emitStream(const std::string& text,
                                   ILlmEngine::TokenCallback onToken) const {
    if (!flags_.enableStreaming || !onToken || text.empty()) {
        return;
    }
    const std::vector<std::string> chars = Tokenizer::splitUtf8Chars(text);
    if (chars.size() <= 1) {
        onToken(text);
        return;
    }
    for (std::size_t i = 0; i < chars.size(); ++i) {
        onToken(chars[i]);
    }
}

void ResponseGenerator::setPromptBuilder(const PromptBuilder& promptBuilder) {
    promptBuilder_ = promptBuilder;
    flags_ = promptBuilder_.flags();
}

void ResponseGenerator::setValidator(const InputValidator* validator) {
    validator_ = validator;
}

bool ResponseGenerator::wouldBlockInput(const std::string& userInput) const {
    if (!flags_.enableSecurity || validator_ == nullptr) {
        return false;
    }
    return validator_->checkSecurity(userInput).blocked;
}

void ResponseGenerator::setPersona(Persona* persona) {
    persona_ = persona;
}

void ResponseGenerator::setPipelineStream(std::ostream* stream) {
    pipelineStream_ = stream;
}

void ResponseGenerator::setAutoMemoryWriteback(bool enabled) {
    autoMemoryWriteback_ = enabled;
}

const char* ResponseGenerator::pipelineStepLabel(int stage) {
    switch (stage) {
        case PipelineStep::InputValidation:
            return "1/10 输入验证(InputValidator)";
        case PipelineStep::CacheCheck:
            return "2/10 缓存检查(IntelligentCache)";
        case PipelineStep::JailbreakCheck:
            return "3/10 越狱检测(黑名单硬拦截)";
        case PipelineStep::LoadPersona:
            return "4/10 加载Persona(含GameContext应用)";
        case PipelineStep::KnowledgeRetrieval:
            return "5/10 知识库检索(世界+角色)";
        case PipelineStep::MemoryRetrieval:
            return "6/10 记忆检索(Hot/Warm/Cold)";
        case PipelineStep::PromptAssembly:
            return "7/10 Prompt拼装(PromptBuilder)";
        case PipelineStep::LlmGeneration:
            return "8/10 LLM生成(流式)";
        case PipelineStep::ToolInterception:
            return "9/10 工具调用拦截(search_memory/add_item)";
        case PipelineStep::MemoryWriteback:
            return "10/10 写入MemoryBank";
        default:
            return "未知步骤";
    }
}

void ResponseGenerator::emitPipelineStep(int stage) const {
    if (pipelineStream_ == nullptr) {
        return;
    }
    (*pipelineStream_) << "[调用顺序] " << pipelineStepLabel(stage) << "\n";
}

void ResponseGenerator::emitMemoryWriteback(GenerateResult& result,
                                            const std::string& emotion,
                                            const std::string& userInput) const {
    if (!autoMemoryWriteback_ || memoryBank_ == nullptr) {
        return;
    }
    if (result.mode != GenerateMode::Llm &&
        result.mode != GenerateMode::FallbackTemplate &&
        result.mode != GenerateMode::Cache) {
        return;
    }
    if (result.text.empty()) {
        return;
    }
    emitPipelineStep(PipelineStep::MemoryWriteback);
    const std::string stored =
        !result.emoteDialogue.empty() ? result.emoteDialogue : result.text;
    if (stored.empty()) {
        return;
    }
    const GameContext& context = gameContext();
    MemoryBank::MemoryEvent event;
    event.text = "assistant: " + stored;
    event.speakerId = "assistant";
    event.eventType = "dialogue";
    event.location = context.npcLocation;
    event.gameTime = context.gameTime;
    event.importance = MemoryBank::weightFromEmotion(emotion);
    memoryBank_->appendEvent(event);
    memoryBank_->recordTurnFacts(userInput, stored, context.gameTime,
                                 context.npcLocation);
    if (result.mode != GenerateMode::Cache) {
        const std::string target = promptBuilder_.dialoguePartner().id;
        memoryBank_->observeReply(target.empty() ? std::string("player") : target,
                                  stored);
    }
    if (!memoryBank_->persistenceHealthy()) {
        result.persistenceDegraded = true;
        result.persistenceError = "记忆写回失败，本次对话可能未完整保存";
    }
}

void ResponseGenerator::setGameContext(const GameContext& gameContext) {
    promptBuilder_.setGameContext(gameContext);
}

void ResponseGenerator::setGameContextTarget(GameContext* gameContext) {
    gameContextTarget_ = gameContext;
    if (gameContext != nullptr) {
        promptBuilder_.setGameContext(*gameContext);
    }
}

const GameContext& ResponseGenerator::gameContext() const {
    if (gameContextTarget_ != nullptr) {
        return *gameContextTarget_;
    }
    return promptBuilder_.gameContext();
}

void ResponseGenerator::setWarningStream(std::ostream* stream) {
    warningStream_ = stream;
}

void ResponseGenerator::setFlags(const FeatureFlags& flags) {
    flags_ = flags;
    promptBuilder_.setFlags(flags);
}

const FeatureFlags& ResponseGenerator::flags() const {
    return flags_;
}

const edai::ContextTrace& ResponseGenerator::lastContextTrace() const {
    return promptBuilder_.lastContextTrace();
}

std::string ResponseGenerator::pick(const std::vector<std::string>& items) const {
    std::uniform_int_distribution<std::size_t> dist(0, items.size() - 1);
    return items[dist(rng_)];
}

std::string ResponseGenerator::replaceAll(std::string text, const std::string& from,
                                          const std::string& to) {
    if (from.empty()) {
        return text;
    }
    std::size_t pos = 0;
    while ((pos = text.find(from, pos)) != std::string::npos) {
        text.replace(pos, from.size(), to);
        pos += to.size();
    }
    return text;
}

bool ResponseGenerator::containsNaturalEndPhrase(const std::string& text) {
    static const char* kPhrases[] = {
        "再见", "回头聊", "先走了", "改天", "该去干活", "天色不早"};
    for (const char* phrase : kPhrases) {
        if (text.find(phrase) != std::string::npos) {
            return true;
        }
    }
    return false;
}

void ResponseGenerator::applyNaturalEnd(const std::string& replyText) const {
    if (persona_ == nullptr) {
        return;
    }
    if (persona_->talkWillingness() >= 60) {
        return;
    }
    if (!containsNaturalEndPhrase(replyText)) {
        return;
    }
    persona_->setTalkWillingness(0);
    if (warningStream_ != nullptr) {
        (*warningStream_) << "[对话结束] NPC 主动结束了对话" << std::endl;
    }
}

void ResponseGenerator::warnFallback(const std::string& reason) const {
    if (warningStream_ == nullptr) {
        return;
    }
    (*warningStream_) << "[警告] " << reason << std::endl;
}

std::string ResponseGenerator::trimCopy(const std::string& text) {
    const std::string space = " \t\r\n";
    const std::size_t start = text.find_first_not_of(space);
    if (start == std::string::npos) {
        return std::string();
    }
    const std::size_t end = text.find_last_not_of(space);
    return text.substr(start, end - start + 1);
}

std::string ResponseGenerator::formatEmoteDisplay(const std::string& action,
                                                 const std::string& dialogue) {
    if (action.empty()) {
        return dialogue;
    }
    if (dialogue.empty()) {
        return "[动作] " + action;
    }
    return "[动作] " + action + " / [对话] " + dialogue;
}

ResponseGenerator::EmoteParts ResponseGenerator::parseEmote(const std::string& text) {
    EmoteParts parts;
    const std::string openFull = "（";
    const std::string closeFull = "）";
    std::string action;
    std::string dialogue;
    std::size_t i = 0;
    while (i < text.size()) {
        if (text[i] == '(') {
            const std::size_t end = text.find(')', i + 1);
            if (end == std::string::npos) {
                dialogue += text.substr(i);
                break;
            }
            const std::string inner = trimCopy(text.substr(i + 1, end - i - 1));
            if (!inner.empty()) {
                if (!action.empty()) {
                    action += "；";
                }
                action += inner;
            }
            i = end + 1;
            continue;
        }
        if (i + openFull.size() <= text.size() &&
            text.compare(i, openFull.size(), openFull) == 0) {
            const std::size_t end = text.find(closeFull, i + openFull.size());
            if (end == std::string::npos) {
                dialogue += text.substr(i);
                break;
            }
            const std::string inner =
                trimCopy(text.substr(i + openFull.size(),
                                     end - (i + openFull.size())));
            if (!inner.empty()) {
                if (!action.empty()) {
                    action += "；";
                }
                action += inner;
            }
            i = end + closeFull.size();
            continue;
        }
        dialogue += text[i];
        ++i;
    }
    parts.action = trimCopy(action);
    parts.dialogue = trimCopy(dialogue);
    parts.display = formatEmoteDisplay(parts.action, parts.dialogue);
    return parts;
}

void ResponseGenerator::applyEmote(GenerateResult* result) const {
    if (result == nullptr) {
        std::cerr << "[警告] 动作描写解析失败：结果为空" << std::endl;
        return;
    }
    if (!flags_.enableEmote) {
        result->emoteAction.clear();
        result->emoteDialogue = result->text;
        result->displayText = result->text;
        return;
    }
    const EmoteParts parts = parseEmote(result->text);
    result->emoteAction = parts.action;
    result->emoteDialogue = parts.dialogue;
    if (parts.action.empty()) {
        result->emoteDialogue = result->text;
        result->displayText = result->text;
        return;
    }
    result->displayText = parts.display;
}
