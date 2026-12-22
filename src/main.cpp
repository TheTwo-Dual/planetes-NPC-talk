#include "DebugCommands.h"
#include "DialogueMemory.h"
#include "Entity.h"
#include "FeatureFlags.h"
#include "FileLock.h"
#include "GameContext.h"
#include "InputValidator.h"
#include "IntelligentCache.h"
#include "KnowledgeBase.h"
#include "LlamaCppEngine.h"
#include "LlmConfig.h"
#include "Lorebook.h"
#include "MemoryBank.h"
#include "MemorySummarizer.h"
#include "MockLlmEngine.h"
#include "Persona.h"
#include "PromptBuilder.h"
#include "QueryRewriter.h"
#include "ResponseGenerator.h"
#include "SentimentAnalyzer.h"
#include "Tokenizer.h"
#include "UserProfile.h"
#include "platform/Platform.h"

#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

namespace {

std::string joinTokens(const std::vector<std::string>& tokens) {
    std::string out;
    for (std::size_t i = 0; i < tokens.size(); ++i) {
        if (i > 0) {
            out += "/";
        }
        out += tokens[i];
    }
    return out;
}

bool isQuitCommand(const std::string& text) {
    return text == "quit" || text == "exit" || text == "退出" || text == "q";
}

bool envTruthy(const char* name) {
    const char* value = std::getenv(name);
    if (value == nullptr) {
        return false;
    }
    const std::string text(value);
    return text == "1" || text == "on" || text == "true" || text == "yes" ||
           text == "mock";
}

}

int main() {
    platform::setUtf8Console();
    platform::resetColor();

    InputValidator validator;
    Tokenizer tokenizer;
    KnowledgeBase knowledgeBase;

    const LlmConfig llmConfig = LlmConfig::fromEnvOrDefaults();
    FeatureFlags flags = FeatureFlags::fromEnv();
    PromptBuilder promptBuilder(llmConfig);
    promptBuilder.setFlags(flags);
    Persona persona;
    std::string personaPath = "data/personas/mayor.txt";
    if (const char* envPersona = std::getenv("EDAI_PERSONA_PATH")) {
        if (envPersona[0] != '\0') {
            personaPath = envPersona;
        }
    }
    bool personaLoaded = persona.loadPersona(personaPath);
    const std::string personaRole =
        personaLoaded ? MemoryBank::roleFromPersona(persona.name(), personaPath)
                      : std::string("mayor");
    std::filesystem::create_directories("data/saves");
    edai::FileLock processLock("data/saves/" + personaRole + ".lock");
    if (!processLock.acquired()) {
        std::cerr << "[持久化] 角色 " << personaRole
                  << " 正在被另一个进程使用，拒绝并发写入。\n";
        return 1;
    }
    const std::string personaStatePath = "data/saves/" + personaRole + ".state";
    if (personaLoaded) {
        persona.loadState(personaStatePath);
        promptBuilder.setPersona(&persona);
    }
    Lorebook lorebook;
    const bool loreLoaded = lorebook.loadFromFile("data/lorebook.txt");
    if (loreLoaded && flags.enableLorebook) {
        promptBuilder.setLorebook(&lorebook);
    }
    MockLlmEngine mockEngine;
    const bool useMock = envTruthy("EDAI_LLM_MOCK");
    // Do not construct LlamaCppEngine in mock mode: its constructor loads the
    // GGUF file, and mock runs must stay model-free.
    std::unique_ptr<LlamaCppEngine> mainHolder;
    if (!useMock) {
        mainHolder.reset(new LlamaCppEngine(llmConfig));
    }
    ILlmEngine* mainEngine = useMock ? static_cast<ILlmEngine*>(&mockEngine)
                                     : static_cast<ILlmEngine*>(mainHolder.get());
    std::unique_ptr<LlamaCppEngine> routerHolder;
    ILlmEngine* systemEngine = mainEngine;
    if (useMock) {
        std::cout << "[装配] LLM 引擎：Mock（EDAI_LLM_MOCK）\n";
    } else if (!llmConfig.routerModelPath.empty()) {
        LlmConfig routerCfg = llmConfig;
        routerCfg.modelPath = llmConfig.routerModelPath;
        routerHolder.reset(new LlamaCppEngine(routerCfg));
        systemEngine = routerHolder.get();
        std::cout << "[装配] 系统任务引擎：独立\n";
        if (!routerHolder->isReady()) {
            std::cerr << "[警告] 系统任务引擎未就绪，回退主引擎"
                      << (routerHolder->lastError().empty()
                              ? std::string()
                              : ("：" + routerHolder->lastError()))
                      << std::endl;
            systemEngine = mainEngine;
        }
    } else {
        std::cout << "[装配] 系统任务引擎：主引擎复用\n";
    }
    IntelligentCache cache(100, "cache.dat");
    if (flags.enableCache) {
        cache.loadFromFile();
    }
    DialogueMemory memory(2, llmConfig.memoryMode);
    UserProfile profile("data/user_profile.txt");
    profile.load();
    SentimentAnalyzer sentiment;
    std::string memoryRole = personaRole;
    if (memoryRole.empty()) {
        memoryRole = "mayor";
    }
    MemoryBank memoryBank(memoryRole, ".");
    MemorySummarizer memorySummarizer(systemEngine);
    memoryBank.setEnableLlmSummary(flags.enableLlmSummary);
    memoryBank.setWarmSummarizer([&memorySummarizer](const std::string& text) {
        return memorySummarizer.summarizeWarm(text);
    });
    memoryBank.setColdSummarizer([&memorySummarizer](const std::string& text) {
        return memorySummarizer.summarizeCold(text);
    });
    GameContext gameContext;
    Entity partner;
    partner.id = "player";
    partner.name = profile.resolvedName();
    memoryBank.setCurrentSpeaker(partner.id);
    promptBuilder.setDialoguePartner(partner);
    if (flags.enableMemoryBank) {
        memoryBank.load();
    }
    ResponseGenerator generator(42, mainEngine, promptBuilder);
    generator.setFlags(flags);
    generator.setIntentEngine(systemEngine);
    generator.setGameContextTarget(&gameContext);
    generator.setValidator(&validator);
    if (personaLoaded) {
        generator.setPersona(&persona);
    }
    if (flags.enableCache) {
        generator.setCache(&cache);
    }
    if (flags.enableMemoryBank) {
        generator.setMemoryBank(&memoryBank);
        generator.setAutoMemoryWriteback(true);
        promptBuilder.setMemoryBank(&memoryBank);
        generator.setPromptBuilder(promptBuilder);
    }

    const std::string worldDir = "data/knowledge/world";
    bool loaded = knowledgeBase.loadWorld(worldDir);
    if (personaLoaded && !persona.knowledgeDir().empty()) {
        loaded = knowledgeBase.loadPersonaKnowledge(
                     persona.knowledgeDir(),
                     KnowledgeBase::personaLabelFromName(persona.name())) ||
                 loaded;
    }
    std::cout << "EnhancedDialogueAI MVP\n";
    if (loaded) {
        std::cout << "知识库已加载: 文档 " << knowledgeBase.documentCount()
                  << "，句子 " << knowledgeBase.sentenceCount()
                  << "（世界 " << knowledgeBase.worldSentenceCount()
                  << " / 角色 " << knowledgeBase.personaSentenceCount() << "）"
                  << "，词项 " << knowledgeBase.indexedTokenCount() << "\n";
    } else {
        std::cout << "警告: 未能从 " << worldDir << " 加载知识库，将使用默认回复。\n";
    }
    if (useMock) {
        std::cout << "LLM 已就绪: Mock 引擎（EDAI_LLM_MOCK）\n";
    } else if (mainEngine->isReady()) {
        std::cout << "LLM 已就绪: " << llmConfig.modelPath
                  << " n_ctx=" << llmConfig.nCtx
                  << " n_predict=" << llmConfig.nPredict
                  << " n_threads=" << llmConfig.nThreads << "\n";
    } else {
        std::cout << "[警告] " << mainEngine->lastError()
                  << "，对话将回退到模板模式。\n";
    }
    if (const char* rawPrompt = std::getenv("EDAI_RAW_PROMPT")) {
        if (rawPrompt[0] != '\0') {
            std::cout << mainEngine->generate(rawPrompt) << std::endl;
            return 0;
        }
    }
    if (llmConfig.memoryMode == MemoryMode::WINDOW_ONLY) {
        std::cout << "记忆模式: WINDOW_ONLY（仅滑动窗口）\n";
    } else {
        std::cout << "记忆模式: WINDOW_WITH_SUMMARY（滑动窗口 + 历史摘要）\n";
    }
    if (personaLoaded) {
        std::cout << "当前角色: " << persona.name()
                  << " 好感度=" << persona.affection()
                  << " 状态=" << persona.currentState() << "\n";
    } else {
        std::cout << "当前角色: 默认智能NPC助手（未加载 " << personaPath << "）\n";
    }
    if (loreLoaded) {
        std::cout << "世界书: 已加载 " << lorebook.size() << " 条设定\n";
    }
    std::cout << "角色记忆: " << memoryBank.filePath()
              << "（" << memoryBank.size() << " 条）\n";
    std::cout << "功能开关: " << flags.describe() << "\n";
    std::cout << "输入问题开始对话，输入 /help 查看调试指令，输入 quit 退出。\n";

    DebugContext debugCtx;
    debugCtx.persona = &persona;
    debugCtx.personaPath = &personaPath;
    debugCtx.personaLoaded = &personaLoaded;
    debugCtx.personaDir = "data/personas";
    debugCtx.lorebook = &lorebook;
    debugCtx.memoryBank = &memoryBank;
    debugCtx.memoryRole = &memoryRole;
    debugCtx.cache = &cache;
    debugCtx.promptBuilder = &promptBuilder;
    debugCtx.generator = &generator;
    debugCtx.gameContext = &gameContext;
    debugCtx.flags = &flags;
    debugCtx.knowledgeBase = &knowledgeBase;
    debugCtx.engine = mainEngine;
    debugCtx.routerEngine = systemEngine;
    debugCtx.worldKnowledgeDir = worldDir;
    DebugCommands debug(debugCtx);

    while (true) {
        std::cout << "> " << std::flush;
        std::string line;
        if (!std::getline(std::cin, line)) {
            break;
        }

        const InputValidator::ValidationResult checked = validator.validate(line);
        if (!checked.isValid) {
            std::cout << "校验失败: " << checked.errorMessage << "\n";
            continue;
        }
        if (isQuitCommand(checked.sanitizedInput)) {
            std::cout << "再见。\n";
            break;
        }
        if (DebugCommands::isCommand(checked.sanitizedInput)) {
            std::cout << debug.execute(checked.sanitizedInput) << "\n";
            continue;
        }

        const Tokenizer::Result tokens = tokenizer.tokenize(checked.sanitizedInput);
        QueryRewriter rewriter(systemEngine);
        const QueryRewriter::SearchResult rewritten =
            rewriter.search(knowledgeBase, checked.sanitizedInput, 3,
                            flags.enableQueryRewrite, &std::cerr);
        const std::vector<KnowledgeBase::Hit>& hits = rewritten.hits;
        const std::string emotion =
            flags.enableSentiment ? sentiment.analyze(checked.sanitizedInput)
                                  : std::string();
        profile.recordInteraction();
        if (personaLoaded) {
            persona.applyUserInput(checked.sanitizedInput);
        }

        std::cout << "分词: " << joinTokens(tokens.allTokens) << "\n";
        if (rewritten.rewritten) {
            std::cout << "检索查询: " << rewritten.rewrittenQuery << "\n";
        }
        if (hits.empty()) {
            std::cout << "检索: (无命中)\n";
        } else {
            for (std::size_t i = 0; i < hits.size(); ++i) {
                std::cout << "检索[" << i << "]: score=" << hits[i].score
                          << " [" << hits[i].displayText() << "]\n";
            }
        }

        if (flags.enableMemoryBank &&
            !generator.wouldBlockInput(checked.sanitizedInput)) {
            memoryBank.appendMemory("user", checked.sanitizedInput, emotion);
        }

        generator.setGameContext(gameContext);
        std::cout << "AI: " << std::flush;
        ILlmEngine::TokenCallback onToken;
        if (flags.enableStreaming && !flags.enableEmote) {
            onToken = [](const std::string& piece) {
                std::cout << piece << std::flush;
            };
        }
        const ResponseGenerator::GenerateResult reply =
            generator.generateWithContext(
                checked.sanitizedInput, hits, &profile, &memory, emotion, onToken);
        if (reply.persistenceDegraded) {
            std::cerr << "[持久化] " << reply.persistenceError << "\n";
        }
        // 直连流式只在非 JSON、非 emote 模式开启；JSON 模式先解析再按
        // displayText 输出，缓存/拒绝/安全拦截不流式。
        const bool streamed =
            static_cast<bool>(onToken) &&
            (reply.mode == ResponseGenerator::GenerateMode::Llm ||
             reply.mode == ResponseGenerator::GenerateMode::FallbackTemplate);
        if (!streamed) {
            if (!reply.displayText.empty()) {
                std::cout << reply.displayText;
            } else {
                std::cout << reply.text;
            }
        }
        std::cout << "\n";

        // 步骤 10/10（写入 MemoryBank）已由 ResponseGenerator 内部完成；
        // 这里只维护短期滑动窗口，避免重复写入。JSON 模式的 history 存规范
        // JSON，摘要仍使用纯 dialogue。
        if (reply.mode != ResponseGenerator::GenerateMode::TalkRefused &&
            reply.mode != ResponseGenerator::GenerateMode::SecurityBlocked) {
            const std::string plainReply =
                reply.emoteDialogue.empty() ? reply.text : reply.emoteDialogue;
            const std::string historyReply =
                flags.enableJsonOutput && reply.jsonParsed &&
                        !reply.canonicalJson.empty()
                    ? reply.canonicalJson
                    : plainReply;
            memory.addUser(checked.sanitizedInput);
            memory.addAssistant(historyReply, plainReply);
        }
        if (!profile.save()) {
            std::cerr << "[持久化] 用户档案写入失败。\n";
        }
        if (personaLoaded) {
            if (reply.mode != ResponseGenerator::GenerateMode::TalkRefused) {
                persona.applyTalkTurn(emotion);
            }
            if (!persona.saveState(personaStatePath)) {
                std::cerr << "[持久化] 角色状态写入失败。\n";
            }
        }
    }
    if (flags.enableCache && !cache.saveToFile()) {
        std::cerr << "[持久化] 对话缓存写入失败。\n";
    }
    return 0;
}
