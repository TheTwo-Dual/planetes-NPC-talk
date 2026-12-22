#include "ActionParser.h"
#include "KnowledgeBase.h"
#include "MockLlmEngine.h"
#include "Persona.h"
#include "PromptBuilder.h"
#include "ResponseGenerator.h"

#include <chrono>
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

}

int main() {
    writeFile("testdata/persona_mayor_state.txt",
              "name=村长\n"
              "personality=你是这座村子的村长，说话稳重温和。\n"
              "knowledge=data/weather.txt\n");

    Persona persona;
    expectTrue("load_persona", persona.loadPersona("testdata/persona_mayor_state.txt"));
    expectTrue("default_affection_50", persona.affection() == 50);
    expectTrue("default_state_idle", persona.currentState() == "空闲");

    persona.applyUserInput("送你礼物");
    expectTrue("gift_affection_60", persona.affection() == 60);
    expectTrue("gift_keeps_idle", persona.currentState() == "空闲");
    std::cout << "after gift affection=" << persona.affection()
              << " state=" << persona.currentState() << "\n";

    persona.applyUserInput("开战吧");
    expectTrue("battle_state", persona.currentState() == "战斗中");
    expectTrue("battle_keeps_affection", persona.affection() == 60);
    std::cout << "after battle affection=" << persona.affection()
              << " state=" << persona.currentState() << "\n";

    persona.applyUserInput("休息一下");
    expectTrue("rest_idle", persona.currentState() == "空闲");

    persona.setAffection(95);
    persona.applyUserInput("送你礼物");
    expectTrue("affection_clamped_100", persona.affection() == 100);

    persona.setAffection(95);
    persona.setCurrentState("战斗中");
    expectTrue("save_persona", persona.save("testdata/persona_mayor_state.txt"));
    Persona reloaded;
    expectTrue("reload_persona", reloaded.loadPersona("testdata/persona_mayor_state.txt"));
    expectTrue("runtime_affection_not_in_config", reloaded.affection() == 50);
    expectTrue("runtime_state_not_in_config", reloaded.currentState() == "空闲");

    persona.setAffection(50);
    persona.setCurrentState("空闲");

    PromptBuilder builder;
    builder.setPersona(&persona);
    const std::string prompt = builder.buildChatMl("给我一把铁剑", sampleHits());
    std::cout << "===== system with state+tools =====\n" << prompt
              << "===== end =====\n";
    expectTrue("prompt_has_affection",
               prompt.find("当前好感度：50") != std::string::npos);
    expectTrue("prompt_has_idle_state",
               prompt.find("状态：空闲") != std::string::npos);
    expectTrue("role_prompt_no_search_tool",
               prompt.find("{\"action\": \"search_memory\", \"query\": \"关键词\"}") ==
                   std::string::npos);
    expectTrue("role_prompt_no_add_item_tool",
               prompt.find("{\"action\": \"add_item\", \"item\": \"物品名\"}") ==
                   std::string::npos);
    expectTrue("role_prompt_no_start_quest_tool",
               prompt.find("{\"action\": \"start_quest\", \"quest\": \"任务名\"}") ==
                   std::string::npos);
    expectTrue("role_prompt_no_tool_anchor",
               prompt.find("你必须只输出 JSON，不要输出自然语言解释") ==
                   std::string::npos);

    const ActionParser::ToolCall mixed = ActionParser::parseAddItem(
        "拿好。{\"action\":\"add_item\",\"item\":\"铁剑\"}路上小心。");
    expectTrue("parse_add_item", mixed.found && mixed.item == "铁剑");
    const std::string stripped =
        ActionParser::stripJson("拿好。{\"action\":\"add_item\",\"item\":\"铁剑\"}路上小心。",
                                mixed);
    std::cout << "stripped=[" << stripped << "]\n";
    expectTrue("strip_keeps_speech",
               stripped.find("拿好") != std::string::npos &&
                   stripped.find("路上小心") != std::string::npos);
    expectTrue("strip_drops_json",
               stripped.find("add_item") == std::string::npos &&
                   stripped.find("{") == std::string::npos);

    const ActionParser::ToolCall quest = ActionParser::parseStartQuest(
        "好。{\"action\":\"start_quest\",\"quest\":\"打造碎星剑\"}");
    expectTrue("parse_start_quest", quest.found && quest.item == "打造碎星剑");
    const std::string questStripped = ActionParser::stripJson(
        "好。{\"action\":\"start_quest\",\"quest\":\"打造碎星剑\"}", quest);
    expectTrue("strip_start_quest_drops_json",
               questStripped.find("start_quest") == std::string::npos &&
                   questStripped.find("好") != std::string::npos);

    MockLlmEngine mock;
    mock.setStreamDelay(std::chrono::milliseconds(0));
    mock.enqueueReply("{\"action\":\"add_item\",\"item\":\"铁剑\"}");
    mock.enqueueReply("拿好这把剑。");
    ResponseGenerator generator(7, &mock, builder);
    std::ostringstream warn;
    generator.setWarningStream(&warn);
    const ResponseGenerator::GenerateResult result =
        generator.generateWithContext("给我一把铁剑", sampleHits());
    std::cout << "action warning=[" << warn.str() << "]";
    std::cout << "final text=[" << result.text << "]\n";
    expectTrue("used_action_tool", result.usedActionTool);
    expectTrue("action_item_sword", result.actionItem == "铁剑");
    expectTrue("action_log",
               warn.str().find("[动作触发] 当前对话对象获得了: 铁剑") != std::string::npos);
    expectTrue("json_stripped_from_reply",
               result.text.find("add_item") == std::string::npos &&
                   result.text.find("{") == std::string::npos);
    expectTrue("speech_kept", result.text.find("拿好这把剑") != std::string::npos);
    expectTrue("two_llm_calls", mock.generateCount() == 2);
    expectTrue("not_memory_tool", !result.usedMemoryTool);
    expectTrue("not_quest_tool", !result.usedQuestTool);

    MockLlmEngine questMock;
    questMock.setStreamDelay(std::chrono::milliseconds(0));
    questMock.enqueueReply("{\"action\":\"start_quest\",\"quest\":\"打造碎星剑\"}");
    questMock.enqueueReply("交给我吧。");
    ResponseGenerator questGen(7, &questMock, builder);
    std::ostringstream questWarn;
    questGen.setWarningStream(&questWarn);
    const ResponseGenerator::GenerateResult questResult =
        questGen.generateWithContext("帮我打一把剑", sampleHits());
    std::cout << "quest warning=[" << questWarn.str() << "]";
    std::cout << "quest final text=[" << questResult.text << "]\n";
    expectTrue("used_quest_tool", questResult.usedQuestTool);
    expectTrue("quest_name", questResult.questName == "打造碎星剑");
    expectTrue("quest_log",
               questWarn.str().find("[任务触发] 开始任务: 打造碎星剑") != std::string::npos);
    expectTrue("quest_json_stripped",
               questResult.text.find("start_quest") == std::string::npos &&
                   questResult.text.find("{") == std::string::npos);
    expectTrue("quest_speech_kept", questResult.text.find("交给我吧") != std::string::npos);

    MockLlmEngine idleMock;
    idleMock.setStreamDelay(std::chrono::milliseconds(0));
    ResponseGenerator idleGen(7, &idleMock, builder);
    std::ostringstream idleWarn;
    idleGen.setWarningStream(&idleWarn);
    const ResponseGenerator::GenerateResult idleResult =
        idleGen.generateWithContext("今天天气怎么样", sampleHits());
    expectTrue("no_action_without_json", !idleResult.usedActionTool);
    expectTrue("no_action_log",
               idleWarn.str().find("[动作触发]") == std::string::npos);
    expectTrue("normal_reply_kept", !idleResult.text.empty());

    if (g_failed != 0) {
        std::cout << "stage10 state tool: FAIL count=" << g_failed << "\n";
        return 1;
    }
    std::cout << "stage10 state tool: PASS\n";
    return 0;
}
