#include "FeatureFlags.h"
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

std::vector<KnowledgeBase::Hit> noHits() {
    return std::vector<KnowledgeBase::Hit>();
}

void writeFile(const std::string& path, const std::string& text) {
    std::ofstream out(path.c_str(), std::ios::trunc);
    out << text;
}

}  // namespace

int main() {
    const std::string dir = "testdata/stage28";
    std::filesystem::create_directories(dir);

    std::cout << "===== 1. Structured event roundtrip =====\n";
    {
        MemoryBank bank("eventnpc", dir);
        bank.clear();
        MemoryBank::MemoryEvent event;
        event.text = "在铁匠铺答应帮玩家修好碎星剑";
        event.speakerId = "npc";
        event.appearanceID = "face_01";
        event.eventType = "quest";
        event.location = "铁匠铺";
        event.gameTime = "黄昏";
        event.importance = 0.9;
        expectTrue("event_appended", bank.appendEvent(event));

        const std::vector<MemoryBank::Hit> hits = bank.search("碎星剑", 3);
        bool found = false;
        for (std::size_t i = 0; i < hits.size(); ++i) {
            if (!contains(hits[i].text, "碎星剑")) {
                continue;
            }
            found = true;
            expectTrue("hit_event_type", hits[i].eventType == "quest");
            expectTrue("hit_location", hits[i].location == "铁匠铺");
            expectTrue("hit_game_time", hits[i].gameTime == "黄昏");
            expectTrue("hit_importance", hits[i].importance > 0.8);
        }
        expectTrue("event_searchable", found);
        const std::string dump = bank.formatLayerDump(MemoryBank::Layer::Hot);
        expectTrue("dump_has_type", contains(dump, "type=quest"));
        expectTrue("dump_has_location", contains(dump, "loc=铁匠铺"));
        expectTrue("dump_has_time", contains(dump, "time=黄昏"));
        bank.flush();
    }

    {
        MemoryBank reloaded("eventnpc", dir);
        expectTrue("event_reloaded", reloaded.load());
        const std::vector<MemoryBank::Hit> hits = reloaded.search("碎星剑", 3);
        bool metadataKept = false;
        for (std::size_t i = 0; i < hits.size(); ++i) {
            if (contains(hits[i].text, "碎星剑") && hits[i].eventType == "quest" &&
                hits[i].location == "铁匠铺" && hits[i].gameTime == "黄昏") {
                metadataKept = true;
            }
        }
        expectTrue("event_metadata_survives_reload", metadataKept);
    }

    std::cout << "===== 2. Importance extends hot retention =====\n";
    {
        MemoryBank retention("retention", dir);
        retention.clear();
        MemoryBank::MemoryEvent low;
        low.text = "低重要度：普通闲聊";
        low.speakerId = "player";
        low.importance = 0.2;
        MemoryBank::MemoryEvent high;
        high.text = "高重要度：答应守夜";
        high.speakerId = "player";
        high.eventType = "promise";
        high.importance = 0.9;
        expectTrue("retention_low_added", retention.appendEvent(low));
        expectTrue("retention_high_added", retention.appendEvent(high));
        for (int i = 0; i < 12; ++i) {
            retention.appendMemory("user", "普通闲聊", "平静");
        }
        const std::string hot = retention.formatLayerDump(MemoryBank::Layer::Hot);
        const std::string warm = retention.formatLayerDump(MemoryBank::Layer::Warm);
        expectTrue("important_event_stays_hot", contains(hot, "高重要度"));
        expectTrue("ordinary_event_moves_warm", contains(warm, "低重要度"));
    }

    std::cout << "===== 3. Legacy layer format still loads =====\n";
    {
        MemoryBank legacy("legacy", dir);
        legacy.clear();
        writeFile(dir + "/memory_bank_legacy.hot.txt",
                  "0.8|7|face_legacy|npc|旧格式记忆\n");
        expectTrue("legacy_loaded", legacy.load());
        const std::vector<MemoryBank::Hit> hits = legacy.search("旧格式", 3);
        expectTrue("legacy_searchable",
                   !hits.empty() && contains(hits[0].text, "旧格式"));
        expectTrue("legacy_default_type",
                   !hits.empty() && hits[0].eventType == "dialogue");
        expectTrue("legacy_speaker", !hits.empty() && hits[0].speakerId == "npc");
    }

    std::cout << "===== 4. Multi-turn behavior eval =====\n";
    const std::string personaPath = dir + "/smith.txt";
    writeFile(personaPath,
              "name=老周\n"
              "occupation=铁匠\n"
              "personality=你是村里的铁匠老周，说话豪爽，记得自己打过的东西。\n"
              "talkWillingness=100\n"
              "state=打铁中\n");
    Persona persona;
    expectTrue("eval_persona_loaded", persona.loadPersona(personaPath));

    FeatureFlags flags;
    flags.enableCache = false;
    flags.enableFunctionCall = false;
    flags.enableEmote = true;
    flags.enableJsonOutput = true;
    PromptBuilder builder;
    builder.setPersona(&persona);
    builder.setFlags(flags);

    MemoryBank memory("evalnpc", dir);
    memory.clear();
    memory.setCurrentAppearance("face_eval");
    MockLlmEngine mock;
    mock.setStreamDelay(std::chrono::milliseconds(0));
    std::ostringstream warnings;
    ResponseGenerator generator(11, &mock, builder);
    generator.setPersona(&persona);
    generator.setMemoryBank(&memory);
    generator.setAutoMemoryWriteback(true);
    generator.setFlags(flags);
    generator.setWarningStream(&warnings);

    int jsonValid = 0;
    int memoryRecall = 0;
    int personaSeen = 0;

    mock.enqueueReply(
        "{\"action\":\"点头\",\"dialogue\":\"碎星剑是三年前留下的。\",\"emotion\":\"怀念\"}");
    const ResponseGenerator::GenerateResult first =
        generator.generateWithContext("碎星剑是什么", noHits());
    if (first.jsonParsed) {
        ++jsonValid;
    }
    expectTrue("eval_first_json", first.jsonParsed);
    expectTrue("eval_first_raw", contains(first.rawModelText, "\"dialogue\""));
    expectTrue("eval_first_reply", contains(first.displayText, "碎星剑"));
    expectTrue("eval_writeback", memory.revision() > 0);

    mock.enqueueReply(
        "{\"action\":\"转身\",\"dialogue\":\"它一直收在仓库里。\",\"emotion\":\"平静\"}");
    const ResponseGenerator::GenerateResult second =
        generator.generateWithContext("碎星剑现在在哪", noHits());
    if (second.jsonParsed) {
        ++jsonValid;
    }
    if (contains(second.prompt, "三年前留下的")) {
        ++memoryRecall;
    }
    if (contains(second.prompt, "老周") || contains(second.prompt, "铁匠")) {
        ++personaSeen;
    }
    expectTrue("eval_second_json", second.jsonParsed);
    expectTrue("eval_memory_recalled", contains(second.prompt, "三年前留下的"));
    expectTrue("eval_persona_in_prompt",
               contains(second.prompt, "老周") || contains(second.prompt, "铁匠"));

    mock.enqueueReply("这不是 JSON");
    const ResponseGenerator::GenerateResult third =
        generator.generateWithContext("再说一遍", noHits());
    expectTrue("eval_invalid_json_falls_back", !third.jsonParsed);
    expectTrue("eval_fallback_text", !third.text.empty());
    expectTrue("eval_json_error_reported", !third.jsonError.empty());

    std::cout << "eval metrics: json_valid=" << jsonValid << "/2"
              << " memory_recall=" << memoryRecall << "/1"
              << " persona=" << personaSeen << "/1\n";

    if (g_failed != 0) {
        std::cout << "stage28 memory event eval: FAIL count=" << g_failed << "\n";
        return 1;
    }
    std::cout << "stage28 memory event eval: PASS\n";
    return 0;
}
