#include "FeatureFlags.h"
#include "GameContext.h"
#include "KnowledgeBase.h"
#include "MockLlmEngine.h"
#include "PromptBuilder.h"
#include "ResponseGenerator.h"

#include <chrono>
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

std::vector<KnowledgeBase::Hit> sampleHits() {
    std::vector<KnowledgeBase::Hit> hits;
    KnowledgeBase::Hit a;
    a.sentence = "今天天气很好";
    a.source = "weather.txt";
    a.score = 15;
    hits.push_back(a);
    return hits;
}

}

int main() {
    MockLlmEngine mock;
    mock.setStreamDelay(std::chrono::milliseconds(0));
    PromptBuilder builder;
    ResponseGenerator generator(7, &mock, builder);

    FeatureFlags flags;
    flags.enableFunctionCall = false;
    flags.enableEmote = false;
    flags.enableCache = false;
    flags.enableStreaming = true;
    generator.setFlags(flags);

    GameContext world;
    generator.setGameContextTarget(&world);

    std::cout << "===== strip thinking + json =====\n";
    mock.enqueueReply(
        "<thinking>先规划一下</thinking>村里果园以苹果闻名\n"
        "```json\n"
        "{\"时间\":\"深夜\",\"位置\":\"村口\",\"状态\":\"休息中\","
        "\"天气\":\"下雨\",\"事件\":\"有人来访\"}\n"
        "```");

    std::ostringstream statusLog;
    generator.setWarningStream(&statusLog);

    std::vector<std::string> chunks;
    std::string streamed;
    const ResponseGenerator::GenerateResult result = generator.generateWithContext(
        "今天天气", sampleHits(), nullptr, nullptr, std::string(),
        [&chunks, &streamed](const std::string& piece) {
            chunks.push_back(piece);
            streamed += piece;
        });

    std::cout << "text=[" << result.text << "]\n";
    std::cout << "statusLog=[" << statusLog.str() << "]\n";
    expectTrue("llm_mode", result.mode == ResponseGenerator::GenerateMode::Llm);
    expectTrue("thinking_stripped", !contains(result.text, "<thinking>"));
    expectTrue("thinking_close_stripped", !contains(result.text, "</thinking>"));
    expectTrue("json_stripped", result.text.find('{') == std::string::npos);
    expectTrue("visible_dialogue", contains(result.text, "村里果园以苹果闻名"));
    expectTrue("stream_matches_text", streamed == result.text);
    expectTrue("stream_no_thinking", !contains(streamed, "<thinking>"));
    expectTrue("stream_no_json", streamed.find('{') == std::string::npos);
    expectTrue("stream_multiple_chunks", chunks.size() >= 4);
    expectTrue("status_log", contains(statusLog.str(), "[状态栏] 已解析并回写 GameContext"));
    expectTrue("ctx_time", world.gameTime == "深夜");
    expectTrue("ctx_location", world.npcLocation == "村口");
    expectTrue("ctx_state", world.npcState == "休息中");
    expectTrue("ctx_weather", world.weather == "下雨");
    expectTrue("ctx_event", world.lastEvent == "有人来访");

    std::cout << "===== empty after strip =====\n";
    mock.enqueueReply("<thinking>只思考</thinking>```json\n{\"时间\":\"清晨\"}\n```");
    GameContext emptyWorld;
    generator.setGameContextTarget(&emptyWorld);
    const ResponseGenerator::GenerateResult silent = generator.generateWithContext(
        "今天天气", sampleHits(), nullptr, nullptr, std::string());
    expectTrue("silent_fallback", silent.text == "（沉默了一下）");
    expectTrue("silent_no_json", silent.text.find('{') == std::string::npos);
    expectTrue("silent_time_written", emptyWorld.gameTime == "清晨");

    if (g_failed != 0) {
        std::cout << "17.5 post process: FAIL count=" << g_failed << "\n";
        return 1;
    }
    std::cout << "17.5 post process: PASS\n";
    return 0;
}
