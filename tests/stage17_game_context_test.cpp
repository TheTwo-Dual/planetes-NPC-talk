#include "DebugCommands.h"
#include "GameContext.h"
#include "KnowledgeBase.h"
#include "MockLlmEngine.h"
#include "Persona.h"
#include "PromptBuilder.h"
#include "ResponseGenerator.h"

#include <chrono>
#include <iostream>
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
    a.sentence = "村民靠打铁和种地过活";
    a.source = "village.txt";
    a.score = 6;
    hits.push_back(a);
    return hits;
}

}

int main() {
    std::cout << "===== GameContext data structure =====\n";
    GameContext ctx;
    expectTrue("default_empty", ctx.empty());

    expectTrue("set_time_alias", ctx.setField("time", "深夜"));
    expectTrue("set_location_alias", ctx.setField("location", "铁匠铺"));
    expectTrue("set_state_alias", ctx.setField("state", "休息中"));
    expectTrue("set_player_alias", ctx.setField("player", "疲惫"));
    expectTrue("set_weather", ctx.setField("weather", "下雨"));
    expectTrue("unknown_key_rejected", !ctx.setField("mood", "开心"));
    expectTrue("not_empty_after_set", !ctx.empty());
    expectTrue("field_time", ctx.gameTime == "深夜");
    expectTrue("field_location", ctx.npcLocation == "铁匠铺");
    expectTrue("field_state", ctx.npcState == "休息中");
    expectTrue("field_player", ctx.playerState == "疲惫");
    expectTrue("field_weather", ctx.weather == "下雨");

    std::string got;
    expectTrue("get_time", ctx.getField("gameTime", &got) && got == "深夜");
    expectTrue("get_unknown_false", !ctx.getField("mood", &got));

    const std::string scene = ctx.describe("老周");
    std::cout << "scene=[" << scene << "]\n";
    expectTrue("scene_has_time", contains(scene, "深夜"));
    expectTrue("scene_has_state", contains(scene, "休息中"));

    std::cout << "===== JSON round trip =====\n";
    const std::string json = ctx.toJson();
    std::cout << "json=[" << json << "]\n";
    GameContext parsed;
    expectTrue("from_json_ok", parsed.fromJson(json));
    expectTrue("json_time", parsed.gameTime == "深夜");
    expectTrue("json_location", parsed.npcLocation == "铁匠铺");
    expectTrue("json_state", parsed.npcState == "休息中");
    expectTrue("json_player", parsed.playerState == "疲惫");
    expectTrue("json_weather", parsed.weather == "下雨");

    GameContext partial;
    expectTrue("from_json_partial", partial.fromJson("{\"gameTime\":\"清晨\",\"weather\":\"晴天\"}"));
    expectTrue("partial_time", partial.gameTime == "清晨");
    expectTrue("partial_weather", partial.weather == "晴天");
    expectTrue("partial_state_empty", partial.npcState.empty());
    expectTrue("from_json_unknown_false", !partial.fromJson("{\"mood\":\"开心\"}"));

    std::cout << "===== Prompt injection =====\n";
    Persona persona;
    persona.setName("老周");
    persona.setTalkWillingness(100);
    PromptBuilder builder;
    builder.setPersona(&persona);

    GameContext night;
    night.gameTime = "深夜";
    night.npcState = "休息中";
    builder.setGameContext(night);
    expectTrue("builder_context_getter", builder.gameContext().npcState == "休息中");

    const std::string promptNight =
        builder.buildChatMl("你好", sampleHits(), nullptr, nullptr, "");
    std::cout << "--- night system prompt ---\n" << promptNight << "\n";
    expectTrue("prompt_has_night", contains(promptNight, "深夜"));
    expectTrue("prompt_has_rest", contains(promptNight, "休息中"));
    expectTrue("prompt_has_scene_tag", contains(promptNight, "【当前场景】"));

    GameContext morning;
    morning.gameTime = "清晨";
    morning.npcState = "打铁";
    builder.setGameContext(morning);
    const std::string promptMorning =
        builder.buildChatMl("你好", sampleHits(), nullptr, nullptr, "");
    std::cout << "--- morning scene line ---\n" << promptMorning << "\n";
    expectTrue("prompt_synced_morning", contains(promptMorning, "清晨"));
    expectTrue("prompt_synced_forge", contains(promptMorning, "打铁"));
    expectTrue("prompt_dropped_night", !contains(promptMorning, "深夜"));
    expectTrue("prompt_dropped_rest", !contains(promptMorning, "休息中"));

    std::cout << "===== ResponseGenerator forwarding (Mock) =====\n";
    MockLlmEngine mock;
    mock.setStreamDelay(std::chrono::milliseconds(0));
    PromptBuilder genBuilder;
    genBuilder.setPersona(&persona);
    ResponseGenerator generator(7, &mock, genBuilder);
    GameContext dusk;
    dusk.gameTime = "黄昏";
    dusk.npcLocation = "村口";
    generator.setGameContext(dusk);
    expectTrue("generator_context_getter", generator.gameContext().gameTime == "黄昏");
    const ResponseGenerator::GenerateResult result =
        generator.generateWithContext("你好", sampleHits(), nullptr, nullptr, "");
    expectTrue("generator_prompt_has_context", contains(result.prompt, "黄昏"));
    expectTrue("generator_prompt_has_location", contains(result.prompt, "村口"));

    std::cout << "===== /game debug command + willingness linkage =====\n";
    GameContext debugCtxGame;
    Persona debugPersona;
    debugPersona.setName("老周");
    debugPersona.setTalkWillingness(100);
    bool personaLoaded = true;
    DebugContext dbg;
    dbg.gameContext = &debugCtxGame;
    dbg.persona = &debugPersona;
    dbg.personaLoaded = &personaLoaded;
    DebugCommands cmd(dbg);

    const std::string setOut = cmd.execute("/game set npcState 休息中");
    std::cout << "setOut=[" << setOut << "]\n";
    expectTrue("dbg_set_ok", contains(setOut, "休息中"));
    expectTrue("dbg_ctx_state", debugCtxGame.npcState == "休息中");
    expectTrue("dbg_persona_state_synced", debugPersona.currentState() == "休息中");

    debugPersona.applyTalkTurn("平静");
    expectTrue("dbg_rest_willingness_minus_30",
               debugPersona.talkWillingness() == 70);

    const std::string showOut = cmd.execute("/game");
    std::cout << "showOut=[" << showOut << "]\n";
    expectTrue("dbg_show_has_state", contains(showOut, "休息中"));

    Persona idlePersona;
    idlePersona.setTalkWillingness(100);
    idlePersona.applyTalkTurn("平静");
    expectTrue("idle_willingness_minus_5", idlePersona.talkWillingness() == 95);

    const std::string clearOut = cmd.execute("/game clear");
    expectTrue("dbg_clear_ok", contains(clearOut, "已清空"));
    expectTrue("dbg_ctx_cleared", debugCtxGame.empty());

    if (g_failed != 0) {
        std::cout << "stage17 game context: FAIL count=" << g_failed << "\n";
        return 1;
    }
    std::cout << "stage17 game context: PASS\n";
    return 0;
}
