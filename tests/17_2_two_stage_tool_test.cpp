#include "IntentClassifier.h"
#include "KnowledgeBase.h"
#include "MemoryBank.h"
#include "MockLlmEngine.h"
#include "Persona.h"
#include "PromptBuilder.h"
#include "ResponseGenerator.h"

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

}  // namespace

int main() {
    std::cout << "===== 1. IntentClassifier parse =====\n";
    const IntentClassifier::Result none = IntentClassifier::parseOutput("NONE");
    expectTrue("parse_none", !none.found && none.kind == IntentClassifier::Kind::None);

    const IntentClassifier::Result blank = IntentClassifier::parseOutput("  \n");
    expectTrue("parse_blank_none", !blank.found);

    const IntentClassifier::Result quest = IntentClassifier::parseOutput(
        "{\"action\":\"start_quest\",\"quest\":\"打造碎星剑\"}");
    expectTrue("parse_start_quest",
               quest.found && quest.kind == IntentClassifier::Kind::StartQuest &&
                   quest.argument == "打造碎星剑");

    const IntentClassifier::Result item = IntentClassifier::parseOutput(
        "{\"action\":\"add_item\",\"item\":\"铁剑\"}");
    expectTrue("parse_add_item",
               item.found && item.kind == IntentClassifier::Kind::AddItem &&
                   item.argument == "铁剑");

    const IntentClassifier::Result memory = IntentClassifier::parseOutput(
        "{\"action\":\"search_memory\",\"query\":\"碎星\"}");
    expectTrue("parse_search_memory",
               memory.found && memory.kind == IntentClassifier::Kind::SearchMemory &&
                   memory.argument == "碎星");

    const std::string intentPrompt = IntentClassifier::buildPrompt("帮我打一把剑");
    expectTrue("intent_prompt_lists_tools",
               contains(intentPrompt, "start_quest") &&
                   contains(intentPrompt, "add_item") &&
                   contains(intentPrompt, "search_memory"));
    expectTrue("intent_prompt_none_rule", contains(intentPrompt, "NONE"));
    expectTrue("intent_prompt_has_start_quest_example",
               contains(intentPrompt,
                        "{\"action\":\"start_quest\",\"quest\":\"任务名\"}"));
    expectTrue("intent_prompt_has_add_item_example",
               contains(intentPrompt, "{\"action\":\"add_item\",\"item\":\"物品名\"}"));
    expectTrue("intent_prompt_has_search_memory_example",
               contains(intentPrompt,
                        "{\"action\":\"search_memory\",\"query\":\"检索关键词\"}"));
    expectTrue("intent_prompt_has_user", contains(intentPrompt, "帮我打一把剑"));

    MockLlmEngine intentMock;
    intentMock.setStreamDelay(std::chrono::milliseconds(0));
    intentMock.enqueueReply("NONE");
    IntentClassifier classifier(&intentMock);
    const IntentClassifier::Result classified = classifier.classify("今天天气怎么样");
    expectTrue("classify_none", !classified.found);
    expectTrue("classify_one_call", intentMock.generateCount() == 1);

    std::cout << "===== 2. Role prompt has no tool protocol =====\n";
    PromptBuilder builder;
    Persona persona;
    std::filesystem::create_directories("testdata/personas");
    writeFile("testdata/personas/stage17_2_smith.txt",
              "name=老周\n"
              "occupation=铁匠\n"
              "personality=你是村里的铁匠老周，说话豪爽。\n"
              "talkWillingness=100\n"
              "state=空闲\n");
    expectTrue("load_smith", persona.loadPersona("testdata/personas/stage17_2_smith.txt"));
    builder.setPersona(&persona);
    const std::string rolePrompt =
        builder.buildChatMl("帮我打一把剑", sampleHits(), nullptr, nullptr, "愤怒");
    expectTrue("role_no_tool_protocol",
               rolePrompt.find("{\"action\": \"start_quest\"") == std::string::npos);
    expectTrue("role_no_json_anchor",
               rolePrompt.find("只输出 JSON") == std::string::npos);
    expectTrue("role_no_fewshot",
               rolePrompt.find("{\"action\": \"add_item\", \"item\": \"铁剑\"}") ==
                   std::string::npos);
    expectTrue("role_keeps_persona", contains(rolePrompt, "老周"));

    const std::string withTool =
        builder.buildChatMl("帮我打一把剑", sampleHits(), nullptr, nullptr, "愤怒",
                            &persona, nullptr, std::string(), "已开始任务：打造碎星剑");
    expectTrue("tool_result_injected", contains(withTool, "【工具结果】已开始任务：打造碎星剑"));

    std::cout << "===== 3. Two-stage start_quest =====\n";
    MockLlmEngine questMock;
    questMock.setStreamDelay(std::chrono::milliseconds(0));
    questMock.enqueueReply("{\"action\":\"start_quest\",\"quest\":\"打造碎星剑\"}");
    questMock.enqueueReply("火候刚好，这把剑我来打。");
    ResponseGenerator questGen(7, &questMock, builder);
    questGen.setPersona(&persona);
    MemoryBank bank("stage17_2_smith", "testdata");
    bank.clear();
    questGen.setMemoryBank(&bank);
    std::ostringstream questWarn;
    questGen.setWarningStream(&questWarn);
    const ResponseGenerator::GenerateResult questResult =
        questGen.generateWithContext("帮我打一把剑", sampleHits(), nullptr, nullptr, "愤怒");
    std::cout << "quest warning=[" << questWarn.str() << "]";
    std::cout << "quest text=[" << questResult.text << "]\n";
    expectTrue("used_quest_tool", questResult.usedQuestTool);
    expectTrue("quest_name", questResult.questName == "打造碎星剑");
    expectTrue("quest_log", contains(questWarn.str(), "[任务触发] 开始任务: 打造碎星剑"));
    expectTrue("final_no_json",
               questResult.text.find("{") == std::string::npos &&
                   questResult.text.find("start_quest") == std::string::npos);
    expectTrue("final_speech", contains(questResult.text, "这把剑我来打"));
    expectTrue("two_llm_calls_quest", questMock.generateCount() == 2);
    expectTrue("role_prompt_has_tool_result",
               contains(questResult.prompt, "【工具结果】已开始任务：打造碎星剑"));
    expectTrue("quest_written_to_memory", bank.size() >= 1);

    std::cout << "===== 4. Two-stage add_item =====\n";
    MockLlmEngine itemMock;
    itemMock.setStreamDelay(std::chrono::milliseconds(0));
    itemMock.enqueueReply("{\"action\":\"add_item\",\"item\":\"铁剑\"}");
    itemMock.enqueueReply("拿好这把剑。");
    ResponseGenerator itemGen(7, &itemMock, builder);
    std::ostringstream itemWarn;
    itemGen.setWarningStream(&itemWarn);
    const ResponseGenerator::GenerateResult itemResult =
        itemGen.generateWithContext("给我一把铁剑", sampleHits());
    expectTrue("used_action_tool", itemResult.usedActionTool);
    expectTrue("action_item", itemResult.actionItem == "铁剑");
    expectTrue("action_log",
               contains(itemWarn.str(), "[动作触发] 当前对话对象获得了: 铁剑"));
    expectTrue("item_final_no_json",
               itemResult.text.find("{") == std::string::npos &&
                   itemResult.text.find("add_item") == std::string::npos);
    expectTrue("item_speech", contains(itemResult.text, "拿好这把剑"));
    expectTrue("two_llm_calls_item", itemMock.generateCount() == 2);

    std::cout << "===== 5. Two-stage search_memory =====\n";
    MemoryBank mayor("mayor", "testdata");
    mayor.clear();
    expectTrue("append_star", mayor.appendMemory("mayor", "玩家给铁剑起名叫碎星"));
    MockLlmEngine memMock;
    memMock.setStreamDelay(std::chrono::milliseconds(0));
    memMock.enqueueReply("{\"action\":\"search_memory\",\"query\":\"碎星\"}");
    memMock.enqueueReply("我记得那把剑叫碎星。");
    ResponseGenerator memGen(7, &memMock, builder);
    memGen.setMemoryBank(&mayor);
    std::ostringstream memWarn;
    memGen.setWarningStream(&memWarn);
    const ResponseGenerator::GenerateResult memResult =
        memGen.generateWithContext("那把剑叫什么？", sampleHits());
    expectTrue("used_memory_tool", memResult.usedMemoryTool);
    expectTrue("tool_query", memResult.toolQuery == "碎星");
    expectTrue("memory_log", contains(memWarn.str(), "[工具触发] 正在检索记忆: 碎星"));
    expectTrue("recalled", contains(memResult.recalledMemories, "玩家给铁剑起名叫碎星"));
    expectTrue("memory_final_no_json",
               memResult.text.find("search_memory") == std::string::npos);
    expectTrue("memory_speech", contains(memResult.text, "碎星"));
    expectTrue("two_llm_calls_memory", memMock.generateCount() == 2);

    std::cout << "===== 6. Stream never leaks intent JSON =====\n";
    MockLlmEngine streamMock;
    streamMock.setStreamDelay(std::chrono::milliseconds(0));
    streamMock.enqueueReply("{\"action\":\"start_quest\",\"quest\":\"打造碎星剑\"}");
    streamMock.enqueueReply("交给我吧。");
    ResponseGenerator streamGen(7, &streamMock, builder);
    std::vector<std::string> chunks;
    std::string streamed;
    const ResponseGenerator::GenerateResult streamResult = streamGen.generateWithContext(
        "帮我打一把剑", sampleHits(), nullptr, nullptr, std::string(),
        [&chunks, &streamed](const std::string& piece) {
            chunks.push_back(piece);
            streamed += piece;
        });
    expectTrue("stream_matches_text", streamed == streamResult.text);
    expectTrue("stream_no_json",
               streamed.find("{") == std::string::npos &&
                   streamed.find("start_quest") == std::string::npos);
    expectTrue("stream_has_speech", contains(streamed, "交给我吧"));
    expectTrue("stream_multiple_chunks", chunks.size() >= 4);
    expectTrue("used_quest_from_intent", streamResult.usedQuestTool);

    std::cout << "===== 7. NONE intent keeps natural reply =====\n";
    MockLlmEngine noneMock;
    noneMock.setStreamDelay(std::chrono::milliseconds(0));
    noneMock.enqueueReply("NONE");
    noneMock.enqueueReply("铁匠铺的火还旺着。");
    ResponseGenerator noneGen(7, &noneMock, builder);
    noneGen.setPersona(&persona);
    std::ostringstream noneWarn;
    noneGen.setWarningStream(&noneWarn);
    const ResponseGenerator::GenerateResult noneResult =
        noneGen.generateWithContext("帮我打一把剑", sampleHits(), nullptr, nullptr, "愤怒");
    expectTrue("none_no_quest", !noneResult.usedQuestTool);
    expectTrue("none_no_item", !noneResult.usedActionTool);
    expectTrue("none_no_memory", !noneResult.usedMemoryTool);
    expectTrue("none_no_auto_intercept",
               noneWarn.str().find("[拦截] 自动触发工具调用") == std::string::npos);
    expectTrue("none_speech", contains(noneResult.text, "铁匠铺的火还旺着"));
    expectTrue("two_llm_calls_none", noneMock.generateCount() == 2);

    if (g_failed != 0) {
        std::cout << "17.2 two stage tool: FAIL count=" << g_failed << "\n";
        return 1;
    }
    std::cout << "17.2 two stage tool: PASS\n";
    return 0;
}
