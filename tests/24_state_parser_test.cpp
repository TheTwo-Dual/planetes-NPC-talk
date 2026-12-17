#include "GameContext.h"
#include "StateParser.h"

#include <iostream>
#include <string>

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

}

int main() {
    std::cout << "===== fenced json =====\n";
    const std::string fenced =
        "先说正事。村里果园以苹果闻名\n"
        "```json\n"
        "{\"时间\":\"深夜\",\"位置\":\"铁匠铺\",\"状态\":\"休息中\","
        "\"天气\":\"下雨\",\"事件\":\"有人来访\",\"玩家状态\":\"疲惫\"}\n"
        "```";
    const StateParser::Result fencedParsed = StateParser::parse(fenced);
    expectTrue("fenced_found", fencedParsed.found);
    expectTrue("fenced_time", fencedParsed.context.gameTime == "深夜");
    expectTrue("fenced_location", fencedParsed.context.npcLocation == "铁匠铺");
    expectTrue("fenced_state", fencedParsed.context.npcState == "休息中");
    expectTrue("fenced_weather", fencedParsed.context.weather == "下雨");
    expectTrue("fenced_event", fencedParsed.context.lastEvent == "有人来访");
    expectTrue("fenced_player", fencedParsed.context.playerState == "疲惫");
    expectTrue("fenced_keeps_dialogue",
               contains(fencedParsed.strippedText, "村里果园以苹果闻名"));
    expectTrue("fenced_strips_json",
               fencedParsed.strippedText.find('{') == std::string::npos);
    expectTrue("fenced_strips_fence",
               fencedParsed.strippedText.find("```") == std::string::npos);

    std::cout << "===== standalone object =====\n";
    const std::string raw =
        "嗯。{\"time\":\"清晨\",\"location\":\"村口\",\"event\":\"鸡叫\"}";
    const StateParser::Result rawParsed = StateParser::parse(raw);
    expectTrue("raw_found", rawParsed.found);
    expectTrue("raw_time", rawParsed.context.gameTime == "清晨");
    expectTrue("raw_location", rawParsed.context.npcLocation == "村口");
    expectTrue("raw_event", rawParsed.context.lastEvent == "鸡叫");
    expectTrue("raw_keeps_prefix", contains(rawParsed.strippedText, "嗯。"));
    expectTrue("raw_strips_object", rawParsed.strippedText.find('{') == std::string::npos);

    std::cout << "===== thinking strip =====\n";
    const std::string thought =
        "<thinking>内部推理</thinking>你好啊";
    expectTrue("strip_thinking",
               StateParser::stripThinking(thought) == "你好啊");
    const StateParser::Result thoughtParsed = StateParser::parse(
        "<thinking>{\"时间\":\"忽略\"}</thinking>白天见。");
    expectTrue("thinking_json_ignored", !thoughtParsed.found);
    expectTrue("thinking_visible", thoughtParsed.strippedText == "白天见。");

    std::cout << "===== mergeInto =====\n";
    GameContext dest;
    dest.gameTime = "黄昏";
    dest.weather = "晴天";
    GameContext incoming;
    incoming.npcLocation = "广场";
    incoming.lastEvent = "集会";
    StateParser::mergeInto(incoming, &dest);
    expectTrue("merge_keeps_time", dest.gameTime == "黄昏");
    expectTrue("merge_keeps_weather", dest.weather == "晴天");
    expectTrue("merge_location", dest.npcLocation == "广场");
    expectTrue("merge_event", dest.lastEvent == "集会");

    std::cout << "===== no json =====\n";
    const StateParser::Result plain = StateParser::parse("只是普通一句话。");
    expectTrue("plain_not_found", !plain.found);
    expectTrue("plain_text", plain.strippedText == "只是普通一句话。");

    if (g_failed != 0) {
        std::cout << "24 state parser: FAIL count=" << g_failed << "\n";
        return 1;
    }
    std::cout << "24 state parser: PASS\n";
    return 0;
}
