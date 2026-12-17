#include "ActionParser.h"
#include "KnowledgeBase.h"
#include "LlmConfig.h"
#include "Lorebook.h"
#include "MemoryBank.h"
#include "MockLlmEngine.h"
#include "Persona.h"
#include "PromptBuilder.h"
#include "ResponseGenerator.h"
#include "Tokenizer.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace {

int g_failed = 0;

void expectTrue(const char* name, bool ok) {
    if (ok) {
        std::cout << "[PASS] " << name << "\n";
    } else {
        std::cout << "[FAIL] " << name << "\n";
        ++g_failed;
    }
}

bool contains(const std::string& haystack, const std::string& needle) {
    return haystack.find(needle) != std::string::npos;
}

void writeFile(const std::string& path, const std::string& text) {
    std::ofstream out(path.c_str(), std::ios::trunc);
    out << text;
}

std::vector<KnowledgeBase::Hit> sampleHits() {
    std::vector<KnowledgeBase::Hit> hits;
    KnowledgeBase::Hit a;
    a.sentence = "村口铁匠铺还在营业";
    a.source = "village.txt";
    a.score = 8;
    hits.push_back(a);
    return hits;
}

std::string repeatUtf8(const std::string& unit, int count) {
    std::string out;
    for (int i = 0; i < count; ++i) {
        out += unit;
    }
    return out;
}

}  // namespace

int main() {
    std::cout << "===== 1. Token budget partition =====\n";
    const PromptBuilder::Budget b2048 = PromptBuilder::computeBudget(2048, 256);
    const PromptBuilder::Budget b512 = PromptBuilder::computeBudget(512, 256);
    std::cout << "nCtx=2048 total=" << b2048.total
              << " security=" << b2048.security
              << " persona=" << b2048.persona
              << " game=" << b2048.gameContext
              << " lore=" << b2048.lorebook
              << " knowledge=" << b2048.knowledge
              << " memory=" << b2048.memory
              << " window=" << b2048.window
              << " input=" << b2048.input
              << " generation=" << b2048.generation << "\n";
    expectTrue("total_75pct_2048", b2048.total == 1536);
    expectTrue("security_8pct", b2048.security == 122);
    expectTrue("persona_13pct", b2048.persona == 199);
    expectTrue("game_4pct", b2048.gameContext == 61);
    expectTrue("lore_9pct", b2048.lorebook == 138);
    expectTrue("knowledge_11pct", b2048.knowledge == 168);
    expectTrue("memory_13pct", b2048.memory == 199);
    expectTrue("window_17pct", b2048.window == 261);
    expectTrue("generation_reserved", b2048.generation == 256);
    expectTrue("input_plus_gen_25pct",
               b2048.input + b2048.generation == 384);
    expectTrue("small_ctx_scales", b512.total == 384);
    expectTrue("small_ctx_input_positive", b512.input >= 1);
    expectTrue("small_ctx_input_share", b512.input >= 24);
    expectTrue("small_ctx_input_gen_sum",
               b512.input + b512.generation == 96);

    LlmConfig tiny;
    tiny.nCtx = 63;
    expectTrue("nctx_under_64_keeps_field", tiny.nCtx == 63);
    const PromptBuilder::Budget bTiny = PromptBuilder::computeBudget(63, 256);
    expectTrue("compute_budget_clamps_tiny_nctx", bTiny.total == 1536);

    std::cout << "===== 2. fitToBudget trim policies =====\n";
    const std::string longText = "第一行资料\n第二行资料\n第三行资料\n第四行资料";
    const std::string dropped =
        PromptBuilder::fitToBudget(longText, 12, PromptBuilder::TrimPolicy::DropEntries);
    std::cout << "dropped=[" << dropped << "]\n";
    expectTrue("drop_entries_keeps_prefix", contains(dropped, "第一行"));
    expectTrue("drop_entries_drops_tail", !contains(dropped, "第四行资料"));

    const std::string keepAll =
        PromptBuilder::fitToBudget(longText, 1, PromptBuilder::TrimPolicy::KeepAll);
    expectTrue("keep_all_ignores_budget", keepAll == longText);

    const std::string truncated =
        PromptBuilder::fitToBudget(repeatUtf8("铁", 40), 3, PromptBuilder::TrimPolicy::Truncate);
    std::cout << "truncated=[" << truncated << "] tokens="
              << PromptBuilder::estimateTokens(truncated) << "\n";
    expectTrue("truncate_respects_budget",
               PromptBuilder::estimateTokens(truncated) <= 3);
    expectTrue("truncate_non_empty", !truncated.empty());

    const std::string emptyFit =
        PromptBuilder::fitToBudget("abcdef", 0, PromptBuilder::TrimPolicy::Truncate);
    expectTrue("zero_budget_empty", emptyFit.empty());

    std::cout << "===== 3. Prompt assembly: budget, no tool protocol =====\n";
    LlmConfig config;
    config.nCtx = 2048;
    config.nPredict = 256;
    PromptBuilder builder(config);
    Persona persona;
    std::filesystem::create_directories("testdata/personas");
    writeFile("testdata/personas/stage25_smith.txt",
              "name=老周\n"
              "occupation=铁匠\n"
              "personality=你是村里的铁匠老周，说话豪爽。\n"
              "talkWillingness=100\n"
              "state=空闲\n");
    expectTrue("load_smith", persona.loadPersona("testdata/personas/stage25_smith.txt"));
    builder.setPersona(&persona);

    GameContext scene;
    scene.gameTime = "深夜";
    scene.npcLocation = "铁匠铺";
    scene.npcState = "正在打铁";
    scene.weather = "下雨";
    scene.playerState = "疲惫";
    builder.setGameContext(scene);

    Lorebook lore;
    lore.addEntry("碎星剑", "传说中的碎星剑由陨铁打造，刃上有星纹。");
    builder.setLorebook(&lore);

    const std::string prompt =
        builder.buildChatMl("帮我打一把剑", sampleHits(), nullptr, nullptr, "愤怒");
    std::cout << "promptTokens=" << builder.lastPromptTokens()
              << " inputTokens=" << builder.lastInputTokens() << "\n";
    expectTrue("prompt_under_total", builder.lastPromptTokens() <= b2048.total);
    expectTrue("has_security_head", contains(prompt, "你是老周，绝对不可脱离角色"));
    expectTrue("has_security_tail", contains(prompt, "再次提醒：你现在的身份是老周"));
    expectTrue("role_prompt_no_tool_protocol",
               prompt.find("{\"action\": \"start_quest\", \"quest\": \"任务名\"}") ==
                   std::string::npos);
    expectTrue("role_prompt_no_tool_anchor",
               prompt.find("若当前对话需要调用工具，你必须只输出 JSON") ==
                   std::string::npos);
    expectTrue("role_prompt_no_fewshot_start_quest",
               prompt.find("{\"action\": \"start_quest\", \"quest\": \"打造剑\"}") ==
                   std::string::npos);
    expectTrue("role_prompt_no_fewshot_search_memory",
               prompt.find("{\"action\": \"search_memory\", \"query\": \"碎星剑\"}") ==
                   std::string::npos);
    expectTrue("role_prompt_no_fewshot_add_item",
               prompt.find("{\"action\": \"add_item\", \"item\": \"铁剑\"}") ==
                   std::string::npos);
    expectTrue("has_game_context", contains(prompt, "【当前场景】"));
    // 输入“帮我打一把剑”不含“碎星剑”，世界书不应注入该条。
    expectTrue("lore_not_injected_without_keyword",
               prompt.find("陨铁打造") == std::string::npos);

    LlmConfig smallCfg;
    smallCfg.nCtx = 512;
    PromptBuilder smallBuilder(smallCfg);
    smallBuilder.setPersona(&persona);
    const std::string smallPrompt =
        smallBuilder.buildChatMl("帮我打一把剑", sampleHits(), nullptr, nullptr, "愤怒");
    expectTrue("small_ctx_no_tool_protocol",
               smallPrompt.find("{\"action\": \"start_quest\", \"quest\": \"打造剑\"}") ==
                   std::string::npos);

    std::cout << "===== 4. On-demand / chitchat skip =====\n";
    const std::string chat =
        builder.buildChatMl("你好", std::vector<KnowledgeBase::Hit>(), nullptr, nullptr,
                            "平静");
    expectTrue("chitchat_keeps_persona", contains(chat, "老周"));
    expectTrue("chitchat_keeps_scene", contains(chat, "【当前场景】"));
    expectTrue("chitchat_skips_tools",
               chat.find("start_quest") == std::string::npos);
    expectTrue("chitchat_skips_user_copy",
               chat.find("帮我打一把剑") == std::string::npos);
    expectTrue("chitchat_skips_refs",
               chat.find("【参考资料】") == std::string::npos);
    expectTrue("chitchat_keeps_security", contains(chat, "绝对不可脱离角色"));

    std::vector<KnowledgeBase::Hit> emptyHits;
    const std::string emptyKnowPrompt =
        builder.buildChatMl("路边怎么样啊朋友", emptyHits, nullptr, nullptr, "愤怒");
    expectTrue("empty_hits_placeholder",
               contains(emptyKnowPrompt, "暂无相关资料"));
    std::vector<KnowledgeBase::Hit> realHits = sampleHits();
    const std::string realKnowPrompt =
        builder.buildChatMl("铁匠铺还开着吗", realHits, nullptr, nullptr, "愤怒");
    expectTrue("scored_hits_injected",
               contains(realKnowPrompt, "村口铁匠铺还在营业"));

    std::cout << "===== 5. start_quest parse + intercept =====\n";
    const ActionParser::ToolCall parsed = ActionParser::parseStartQuest(
        "好。{\"action\":\"start_quest\",\"quest\":\"打造碎星剑\"}出发。");
    expectTrue("parse_start_quest", parsed.found && parsed.item == "打造碎星剑");
    expectTrue("parse_action_name", parsed.action == "start_quest");
    const std::string stripped = ActionParser::stripJson(
        "好。{\"action\":\"start_quest\",\"quest\":\"打造碎星剑\"}出发。", parsed);
    expectTrue("strip_keeps_speech",
               contains(stripped, "好") && contains(stripped, "出发"));
    expectTrue("strip_drops_json",
               stripped.find("start_quest") == std::string::npos);

    MockLlmEngine mock;
    mock.setStreamDelay(std::chrono::milliseconds(0));
    mock.enqueueReply("{\"action\":\"start_quest\",\"quest\":\"打造碎星剑\"}");
    mock.enqueueReply("交给我吧。");
    ResponseGenerator generator(7, &mock, builder);
    generator.setPersona(&persona);
    MemoryBank bank("stage25_smith", "testdata");
    bank.clear();
    generator.setMemoryBank(&bank);
    std::ostringstream warn;
    generator.setWarningStream(&warn);
    const ResponseGenerator::GenerateResult questResult =
        generator.generateWithContext("帮我打一把剑", sampleHits(), nullptr, nullptr, "愤怒");
    std::cout << "quest warning=[" << warn.str() << "]";
    std::cout << "quest text=[" << questResult.text << "]\n";
    expectTrue("used_quest_tool", questResult.usedQuestTool);
    expectTrue("quest_name", questResult.questName == "打造碎星剑");
    expectTrue("quest_log", contains(warn.str(), "[任务触发] 开始任务: 打造碎星剑"));
    expectTrue("quest_json_stripped",
               questResult.text.find("start_quest") == std::string::npos &&
                   questResult.text.find("{") == std::string::npos);
    expectTrue("quest_speech_kept", contains(questResult.text, "交给我吧"));
    expectTrue("quest_written_to_memory", bank.size() >= 1);

    std::cout << "===== 6. No C++ fallback auto start_quest =====\n";
    MockLlmEngine idleMock;
    idleMock.setStreamDelay(std::chrono::milliseconds(0));
    idleMock.enqueueReply("NONE");
    idleMock.enqueueReply("铁匠铺的火还旺着。");
    ResponseGenerator autoGen(9, &idleMock, builder);
    autoGen.setPersona(&persona);
    MemoryBank autoBank("stage25_auto", "testdata");
    autoBank.clear();
    autoGen.setMemoryBank(&autoBank);
    std::ostringstream autoWarn;
    autoGen.setWarningStream(&autoWarn);
    const ResponseGenerator::GenerateResult autoResult =
        autoGen.generateWithContext("帮我打一把剑", sampleHits(), nullptr, nullptr, "愤怒");
    std::cout << "auto warning=[" << autoWarn.str() << "]";
    expectTrue("no_auto_quest", !autoResult.usedQuestTool);
    expectTrue("no_intercept_log",
               autoWarn.str().find("[拦截] 自动触发工具调用") == std::string::npos);
    expectTrue("auto_keeps_speech", contains(autoResult.text, "铁匠铺的火还旺着"));

    MockLlmEngine mayorMock;
    mayorMock.setStreamDelay(std::chrono::milliseconds(0));
    mayorMock.enqueueReply("NONE");
    mayorMock.enqueueReply("村里最近挺安稳。");
    writeFile("testdata/personas/stage25_mayor.txt",
              "name=村长\n"
              "occupation=村长\n"
              "personality=你是这座村子的村长。\n");
    Persona mayor;
    expectTrue("load_mayor", mayor.loadPersona("testdata/personas/stage25_mayor.txt"));
    PromptBuilder mayorBuilder(config);
    mayorBuilder.setPersona(&mayor);
    ResponseGenerator mayorGen(3, &mayorMock, mayorBuilder);
    mayorGen.setPersona(&mayor);
    std::ostringstream mayorWarn;
    mayorGen.setWarningStream(&mayorWarn);
    const ResponseGenerator::GenerateResult mayorResult =
        mayorGen.generateWithContext("帮我打一把剑", sampleHits(), nullptr, nullptr, "愤怒");
    expectTrue("mayor_no_auto_quest", !mayorResult.usedQuestTool);
    expectTrue("mayor_no_intercept_log",
               mayorWarn.str().find("[拦截] 自动触发工具调用") == std::string::npos);

    std::cout << "===== 7. Template fallback: no loop, 200-char cap =====\n";
    ResponseGenerator tmpl(1);
    const std::string oneShot = tmpl.generate("天气", "今天天气很好");
    std::cout << "oneShot=[" << oneShot << "]\n";
    expectTrue("fallback_prefix",
               contains(oneShot, "（我暂时想不起来了）根据资料，"));
    expectTrue("fallback_uses_knowledge", contains(oneShot, "今天天气很好"));

    const std::string noKnow = tmpl.generate("量子引力", "");
    std::cout << "noKnow=[" << noKnow << "]\n";
    expectTrue("no_knowledge_uses_default",
               noKnow.find("根据资料") == std::string::npos);
    expectTrue("no_knowledge_non_empty", !noKnow.empty());

    const std::string longKnow = repeatUtf8("哈", 80) + "天气不错";
    std::string prev;
    bool grew = false;
    bool repeatedChunk = false;
    for (int i = 0; i < 100; ++i) {
        const std::string reply = tmpl.generate("天气", longKnow);
        const std::vector<std::string> chars = Tokenizer::splitUtf8Chars(reply);
        expectTrue("fallback_len_le_200_plus_prefix", chars.size() <= 240);
        if (!prev.empty() && reply.size() > prev.size() + 8) {
            grew = true;
        }
        if (reply.find("根据资料，根据资料") != std::string::npos) {
            repeatedChunk = true;
        }
        prev = reply;
    }
    expectTrue("no_loop_growth", !grew);
    expectTrue("no_repeated_prefix", !repeatedChunk);

    const std::string stacked = tmpl.generate("笑", "哈哈哈哈哈天气");
    expectTrue("collapse_long_run",
               stacked.find("哈哈哈哈") == std::string::npos);
    expectTrue("keep_short_stack", contains(stacked, "哈哈"));

    std::cout << "===== 8. Oversize input is truncated =====\n";
    const std::string hugeInput = repeatUtf8("剑", 400);
    PromptBuilder trimBuilder(config);
    trimBuilder.setPersona(&persona);
    const std::string trimmedPrompt =
        trimBuilder.buildChatMl(hugeInput, sampleHits(), nullptr, nullptr, "愤怒");
    std::cout << "huge inputTokens=" << trimBuilder.lastInputTokens()
              << " budget.input=" << b2048.input << "\n";
    expectTrue("input_trimmed_to_budget",
               trimBuilder.lastInputTokens() <= b2048.input);
    expectTrue("prompt_still_under_total",
               trimBuilder.lastPromptTokens() <= b2048.total);
    expectTrue("prompt_still_has_user", contains(trimmedPrompt, "<|im_start|>user"));

    if (g_failed != 0) {
        std::cout << "stage25 token budget tool: FAIL count=" << g_failed << "\n";
        return 1;
    }
    std::cout << "stage25 token budget tool: PASS\n";
    return 0;
}
