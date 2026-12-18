#include "FeatureFlags.h"
#include "GameContext.h"
#include "IntelligentCache.h"
#include "JsonReply.h"
#include "KnowledgeBase.h"
#include "MemoryBank.h"
#include "MockLlmEngine.h"
#include "Persona.h"
#include "PromptBuilder.h"
#include "ResponseGenerator.h"

#include <chrono>
#include <cstdio>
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
    KnowledgeBase::Hit hit;
    hit.sentence = "铁匠铺的炉火整天烧着";
    hit.source = "forge.txt";
    hit.score = 8;
    hits.push_back(hit);
    return hits;
}

}  // namespace

int main() {
    std::filesystem::create_directories("testdata/stage26");

    std::cout << "===== 1. JsonReply parse =====\n";
    const std::string fenced =
        "```json\n"
        "{\"action\":\"擦了擦汗\",\"dialogue\":\"这炉火太旺了。\","
        "\"emotion\":\"平静\",\"state\":{\"npcState\":\"打铁中\",\"weather\":\"晴\"}}\n"
        "```";
    const JsonReply reply = JsonReply::parse(fenced);
    expectTrue("parse_ok", reply.ok);
    expectTrue("parse_action", reply.action == "擦了擦汗");
    expectTrue("parse_dialogue", reply.dialogue == "这炉火太旺了。");
    expectTrue("parse_emotion", reply.emotion == "平静");
    expectTrue("parse_state_npc", reply.hasState && reply.state.npcState == "打铁中");
    expectTrue("parse_state_weather", reply.state.weather == "晴");
    expectTrue("render_emote",
               reply.render(true) == "[动作] 擦了擦汗 / [对话] 这炉火太旺了。");
    expectTrue("render_plain", reply.render(false) == "（擦了擦汗）这炉火太旺了。");
    expectTrue("memory_text", reply.memoryText() == "这炉火太旺了。");
    const std::string canonical = reply.toJson();
    expectTrue(
        "canonical_json",
        canonical ==
            "{\"action\":\"擦了擦汗\",\"dialogue\":\"这炉火太旺了。\","
            "\"emotion\":\"平静\",\"state\":{\"npcState\":\"打铁中\","
            "\"weather\":\"晴\"}}");
    const JsonReply canonicalRoundTrip = JsonReply::parse(canonical);
    expectTrue("canonical_roundtrip",
               canonicalRoundTrip.ok && canonicalRoundTrip.action == reply.action &&
                   canonicalRoundTrip.dialogue == reply.dialogue &&
                   canonicalRoundTrip.emotion == reply.emotion &&
                   canonicalRoundTrip.state.npcState == "打铁中" &&
                   canonicalRoundTrip.state.weather == "晴");

    const JsonReply unicode =
        JsonReply::parse("{\"dialogue\":\"\\u4f60\\u597d\\n世界\"}");
    expectTrue("parse_unicode", unicode.ok && unicode.dialogue == "你好\n世界");

    const JsonReply loneSurrogate =
        JsonReply::parse("{\"dialogue\":\"\\ud800\"}");
    expectTrue("parse_lone_surrogate",
               loneSurrogate.ok && loneSurrogate.dialogue == "\xEF\xBF\xBD");

    const JsonReply topState =
        JsonReply::parse("{\"dialogue\":\"下雨了。\",\"weather\":\"雨\"}");
    expectTrue("parse_top_state", topState.ok && topState.hasState &&
                                      topState.state.weather == "雨");

    const JsonReply stateString =
        JsonReply::parse("{\"dialogue\":\"我在打铁。\",\"state\":\"打铁中\"}");
    expectTrue("parse_state_string",
               stateString.ok && stateString.state.npcState == "打铁中");

    const JsonReply emptyState =
        JsonReply::parse("{\"action\":\"\",\"dialogue\":\"好。\",\"state\":{}}");
    expectTrue("canonical_omits_empty_state",
               emptyState.ok && emptyState.toJson() ==
                                    "{\"action\":\"\",\"dialogue\":\"好。\"}");

    const JsonReply missing = JsonReply::parse("{\"action\":\"点头\"}");
    expectTrue("parse_missing_dialogue", !missing.ok &&
                                             contains(missing.error, "dialogue"));

    const JsonReply notJson = JsonReply::parse("这不是 JSON");
    expectTrue("parse_not_json", !notJson.ok && contains(notJson.error, "JSON"));

    std::cout << "===== 2. Persona role and state =====\n";
    expectTrue("role_ascii_name",
               MemoryBank::roleFromPersona("Mayor", "data/personas/mayor.txt") ==
                   "mayor");
    expectTrue("role_file_stem",
               MemoryBank::roleFromPersona("老周", "testdata/stage26/smith.txt") ==
                   "smith");
    const std::string hashedRole =
        MemoryBank::roleFromPersona("老周", "testdata/stage26/铁匠.txt");
    expectTrue("role_hash_fallback", hashedRole.rfind("npc_", 0) == 0);

    const std::string personaPath = "testdata/stage26/smith.txt";
    writeFile(personaPath,
              "name=老周\n"
              "occupation=铁匠\n"
              "personality=你是村里的铁匠老周，说话豪爽。\n"
              "talkWillingness=100\n"
              "state=空闲\n");
    Persona persona;
    expectTrue("persona_loaded", persona.loadPersona(personaPath));
    persona.setAffection(77);
    persona.setCurrentState("打铁中");
    persona.setTalkWillingness(42);
    const std::string statePath = "testdata/stage26/smith.state";
    expectTrue("state_saved", persona.saveState(statePath));

    Persona restored;
    expectTrue("restored_loaded", restored.loadPersona(personaPath));
    expectTrue("state_loaded", restored.loadState(statePath));
    expectTrue("state_affection", restored.affection() == 77);
    expectTrue("state_current", restored.currentState() == "打铁中");
    expectTrue("state_willingness", restored.talkWillingness() == 42);

    std::cout << "===== 3. Prompt JSON contract =====\n";
    FeatureFlags flags;
    flags.enableCache = false;
    flags.enableFunctionCall = false;
    flags.enableEmote = true;
    flags.enableJsonOutput = true;

    PromptBuilder builder;
    builder.setPersona(&persona);
    builder.setFlags(flags);
    const std::string jsonPrompt =
        builder.buildChatMl("炉火怎么样", sampleHits());
    expectTrue("prompt_has_json_action", contains(jsonPrompt, "\"action\""));
    expectTrue("prompt_has_json_dialogue", contains(jsonPrompt, "\"dialogue\""));
    expectTrue("prompt_has_json_state", contains(jsonPrompt, "\"state\""));
    expectTrue("prompt_has_canonical_state_keys",
               contains(jsonPrompt, "gameTime/npcLocation/npcState/playerState/"
                                    "weather/lastEvent"));
    expectTrue("prompt_has_field_order",
               contains(jsonPrompt, "字段顺序固定为 action, dialogue, emotion, state"));
    expectTrue("prompt_has_action_required",
               contains(jsonPrompt, "\"action\"：动作/神态，字符串，可为空"));
    expectTrue("prompt_no_emote_rule_in_json",
               !contains(jsonPrompt,
                         "你可以用括号 () 或 （） 来描写你的动作或神态"));

    flags.enableJsonOutput = false;
    builder.setFlags(flags);
    const std::string freePrompt =
        builder.buildChatMl("炉火怎么样", sampleHits());
    expectTrue("prompt_has_emote_rule_in_free",
               contains(freePrompt,
                        "你可以用括号 () 或 （） 来描写你的动作或神态"));
    expectTrue("prompt_no_json_schema_in_free",
               !contains(freePrompt, "\"dialogue\""));

    std::cout << "===== 4. ResponseGenerator parses JSON =====\n";
    flags.enableJsonOutput = true;
    MockLlmEngine mock;
    mock.setStreamDelay(std::chrono::milliseconds(0));
    mock.enqueueReply(
        "{\"action\":\"擦了擦汗\",\"dialogue\":\"这炉火太旺了，你稍等。\","
        "\"emotion\":\"平静\",\"state\":{\"npcState\":\"打铁中\",\"weather\":\"晴\"}}");

    GameContext gameContext;
    PromptBuilder genBuilder;
    genBuilder.setPersona(&persona);
    genBuilder.setFlags(flags);
    ResponseGenerator generator(7, &mock, genBuilder);
    generator.setFlags(flags);
    generator.setPersona(&persona);
    generator.setPromptBuilder(genBuilder);
    generator.setGameContextTarget(&gameContext);
    std::ostringstream warnings;
    generator.setWarningStream(&warnings);

    const ResponseGenerator::GenerateResult generated =
        generator.generateWithContext("炉火怎么样", sampleHits());
    expectTrue("gen_json_parsed", generated.jsonParsed);
    expectTrue("gen_mode_llm",
               generated.mode == ResponseGenerator::GenerateMode::Llm);
    expectTrue("gen_text_dialogue", generated.text == "这炉火太旺了，你稍等。");
    expectTrue("gen_display_action",
               contains(generated.displayText, "[动作] 擦了擦汗"));
    expectTrue("gen_display_dialogue",
               contains(generated.displayText, "[对话] 这炉火太旺了，你稍等。"));
    expectTrue("gen_emotion", generated.npcEmotion == "平静");
    expectTrue("gen_canonical_json", contains(generated.canonicalJson, "\"dialogue\"") &&
                                          contains(generated.canonicalJson,
                                                   "\"npcState\":\"打铁中\""));
    expectTrue("gen_state_npc", gameContext.npcState == "打铁中");
    expectTrue("gen_state_weather", gameContext.weather == "晴");
    expectTrue("gen_prompt_has_json", contains(mock.lastPrompt(), "\"dialogue\""));

    std::cout << "===== 5. Invalid JSON falls back to free text =====\n";
    mock.enqueueReply("这不是 JSON");
    const ResponseGenerator::GenerateResult fallback =
        generator.generateWithContext("再说一次", sampleHits());
    expectTrue("bad_json_not_parsed", !fallback.jsonParsed);
    expectTrue("bad_json_has_error", contains(fallback.jsonError, "JSON"));
    expectTrue("bad_json_text_kept", fallback.text == "这不是 JSON");
    expectTrue("next_prompt_has_state",
               contains(mock.lastPrompt(), "打铁中"));

    std::cout << "===== 6. Cache stores raw JSON and re-parses =====\n";
    std::remove("testdata/stage26/cache.dat");
    IntelligentCache cache(8, "testdata/stage26/cache.dat");
    MockLlmEngine cacheMock;
    cacheMock.setStreamDelay(std::chrono::milliseconds(0));
    cacheMock.enqueueReply("{\"action\":\"点头\",\"dialogue\":\"你好。\"}");

    FeatureFlags cacheFlags = flags;
    cacheFlags.enableCache = true;
    PromptBuilder cacheBuilder;
    cacheBuilder.setPersona(&persona);
    cacheBuilder.setFlags(cacheFlags);
    GameContext cacheContext;
    ResponseGenerator cacheGen(9, &cacheMock, cacheBuilder);
    cacheGen.setFlags(cacheFlags);
    cacheGen.setPersona(&persona);
    cacheGen.setPromptBuilder(cacheBuilder);
    cacheGen.setGameContextTarget(&cacheContext);
    cacheGen.setCache(&cache);
    cacheGen.setWarningStream(&warnings);

    const ResponseGenerator::GenerateResult first =
        cacheGen.generateWithContext("你好", sampleHits());
    expectTrue("cache_first_llm",
               first.mode == ResponseGenerator::GenerateMode::Llm);
    const ResponseGenerator::GenerateResult second =
        cacheGen.generateWithContext("你好", sampleHits());
    expectTrue("cache_second_hit",
               second.mode == ResponseGenerator::GenerateMode::Cache);
    expectTrue("cache_second_json", second.jsonParsed);
    expectTrue("cache_second_text", second.text == "你好。");
    expectTrue("cache_one_generate", cacheMock.generateCount() == 1);

    std::cout << "===== 7. Feature flag description =====\n";
    expectTrue("flags_json_on", contains(flags.describe(), "json=on"));
    flags.enableJsonOutput = false;
    expectTrue("flags_json_off", contains(flags.describe(), "json=off"));

    if (g_failed != 0) {
        std::cout << "stage26 json output: FAIL count=" << g_failed << "\n";
        return 1;
    }
    std::cout << "stage26 json output: PASS\n";
    return 0;
}
