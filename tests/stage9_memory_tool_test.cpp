#include "IntentClassifier.h"
#include "KnowledgeBase.h"
#include "MemoryBank.h"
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
    writeFile("testdata/persona_mayor.txt",
              "name=村长\n"
              "personality=你是这座村子的村长，说话稳重温和。\n"
              "knowledge=data/weather.txt\n");

    MemoryBank mayor("mayor", "testdata");
    MemoryBank smith("blacksmith", "testdata");
    mayor.clear();
    smith.clear();

    expectTrue("append_star_sword",
               mayor.appendMemory("mayor", "玩家给铁剑起名叫碎星"));
    expectTrue("mayor_has_memory", mayor.size() == 1);

    const std::vector<MemoryBank::Hit> smithHits = smith.search("碎星");
    expectTrue("blacksmith_cannot_see_mayor", smithHits.empty());
    std::cout << "smith search 碎星 hits=" << smithHits.size() << "\n";

    const std::vector<MemoryBank::Hit> mayorHits = mayor.search("碎星");
    expectTrue("mayor_finds_star_sword",
               !mayorHits.empty() &&
                   mayorHits[0].text.find("碎星") != std::string::npos);
    std::cout << "mayor recalled=[" << mayor.formatHits(mayorHits) << "]\n";

    Persona persona;
    expectTrue("load_mayor_persona",
               persona.loadPersona("testdata/persona_mayor.txt"));

    PromptBuilder builder;
    builder.setPersona(&persona);
    const std::string prompt = builder.buildChatMl("那把剑叫什么？", sampleHits());
    std::cout << "===== role prompt (no tool protocol) =====\n" << prompt
              << "===== end =====\n";
    expectTrue("role_prompt_no_tool_hint",
               prompt.find("{\"action\": \"search_memory\", \"query\": \"关键词\"}") ==
                   std::string::npos);
    const std::string intentPrompt = IntentClassifier::buildPrompt("那把剑叫什么？");
    expectTrue("intent_prompt_has_search_memory",
               intentPrompt.find("search_memory") != std::string::npos);

    MockLlmEngine mock;
    mock.setStreamDelay(std::chrono::milliseconds(0));
    mock.enqueueReply("{\"action\": \"search_memory\", \"query\": \"碎星\"}");
    mock.enqueueReply("那把剑叫碎星。");
    ResponseGenerator generator(7, &mock, builder);
    generator.setMemoryBank(&mayor);
    std::ostringstream warn;
    generator.setWarningStream(&warn);

    const ResponseGenerator::GenerateResult result =
        generator.generateWithContext("那把剑叫什么？", sampleHits());
    std::cout << "tool warning=[" << warn.str() << "]";
    std::cout << "final text=[" << result.text << "]\n";
    std::cout << "recalled=[" << result.recalledMemories << "]\n";
    std::cout << "second prompt has memory="
              << (result.prompt.find("碎星") != std::string::npos) << "\n";

    expectTrue("used_memory_tool", result.usedMemoryTool);
    expectTrue("tool_query_star", result.toolQuery == "碎星");
    expectTrue("trigger_log",
               warn.str().find("[工具触发] 正在检索记忆: 碎星") != std::string::npos);
    expectTrue("recalled_star_sword",
               result.recalledMemories.find("玩家给铁剑起名叫碎星") != std::string::npos);
    expectTrue("second_prompt_has_memory",
               result.prompt.find("碎星") != std::string::npos);
    expectTrue("final_mentions_memory",
               result.text.find("碎星") != std::string::npos);
    expectTrue("two_llm_calls", mock.generateCount() == 2);

    MockLlmEngine smithMock;
    smithMock.setStreamDelay(std::chrono::milliseconds(0));
    smithMock.enqueueReply("{\"action\": \"search_memory\", \"query\": \"碎星\"}");
    smithMock.enqueueReply("那把剑我没印象。");
    ResponseGenerator smithGen(7, &smithMock, builder);
    smithGen.setMemoryBank(&smith);
    std::ostringstream smithWarn;
    smithGen.setWarningStream(&smithWarn);
    const ResponseGenerator::GenerateResult smithResult =
        smithGen.generateWithContext("那把剑叫什么？", sampleHits());
    std::cout << "smith recalled=[" << smithResult.recalledMemories << "]\n";
    std::cout << "smith text=[" << smithResult.text << "]\n";
    expectTrue("smith_tool_still_triggers", smithResult.usedMemoryTool);
    expectTrue("smith_recall_empty", smithResult.recalledMemories.empty());
    expectTrue("smith_second_prompt_no_star",
               smithResult.prompt.find("玩家给铁剑起名叫碎星") == std::string::npos);

    if (g_failed != 0) {
        std::cout << "stage9 memory tool: FAIL count=" << g_failed << "\n";
        return 1;
    }
    std::cout << "stage9 memory tool: PASS\n";
    return 0;
}
