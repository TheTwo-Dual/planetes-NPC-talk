#include "DialogueMemory.h"
#include "FeatureFlags.h"
#include "IntelligentCache.h"
#include "MemoryBank.h"
#include "MockLlmEngine.h"
#include "PromptBuilder.h"
#include "ResponseGenerator.h"

#include <chrono>
#include <filesystem>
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

}

int main() {
    std::filesystem::create_directories("testdata");
    const std::string cachePath = "testdata/stage27_cache.dat";
    std::filesystem::remove(cachePath);

    std::cout << "===== 1. Cross-layer retrieval =====\n";
    MemoryBank bank("ranger", "testdata");
    bank.clear();
    expectTrue("seed_star",
               bank.appendMemory("user", "碎星剑还在村口吗", "平静"));
    for (int i = 1; i <= 30; ++i) {
        std::ostringstream oss;
        oss << "剑术练习第" << i << "轮";
        bank.appendMemory("user", oss.str(), "平静");
    }
    expectTrue("star_reached_cold", bank.coldSize() > 0);

    const std::vector<MemoryBank::Hit> starHits = bank.search("碎星剑", 5);
    bool coldStar = false;
    bool hotSword = false;
    for (std::size_t i = 0; i < starHits.size(); ++i) {
        if (starHits[i].layer == MemoryBank::Layer::Cold &&
            contains(starHits[i].text, "碎星")) {
            coldStar = true;
        }
        if (starHits[i].layer == MemoryBank::Layer::Hot &&
            contains(starHits[i].text, "剑术")) {
            hotSword = true;
        }
    }
    std::cout << "star hits=" << starHits.size()
              << " coldStar=" << coldStar << " hotSword=" << hotSword << "\n";
    expectTrue("cold_star_surfaces_with_hot_weak_match", coldStar);
    expectTrue("hot_weak_match_still_present", hotSword);
    expectTrue("cold_star_ranked_first",
               !starHits.empty() && contains(starHits[0].text, "碎星"));

    const std::vector<MemoryBank::Hit> recentHits = bank.search("剑术练习第30轮", 3);
    expectTrue("recent_query_prefers_hot",
               !recentHits.empty() &&
                   recentHits[0].layer == MemoryBank::Layer::Hot);

    MemoryBank::InjectionBudget budget;
    budget.tokens = 200;
    const MemoryBank::PromptInjection weakInjection =
        bank.buildPromptInjection("碎星剑", budget);
    expectTrue("cold_fallback_beats_weak_hot",
               contains(weakInjection.text, "【模糊的记忆】"));
    const MemoryBank::PromptInjection strongInjection =
        bank.buildPromptInjection("剑术练习第30轮", budget);
    expectTrue("strong_hot_suppresses_cold",
               !contains(strongInjection.text, "【模糊的记忆】"));

    std::cout << "===== 2. Short follow-up keeps summary =====\n";
    DialogueMemory dialogue(1, MemoryMode::WINDOW_WITH_SUMMARY);
    dialogue.addUser("我想知道碎星剑的来历");
    dialogue.addAssistant("碎星剑是陨铁打造的。");
    dialogue.addUser("它现在在哪");
    dialogue.addAssistant("收在仓库里。");
    expectTrue("summary_created", !dialogue.historicalSummaries().empty());
    expectTrue("summary_keeps_assistant",
               contains(dialogue.formatHistoricalSummaries(), "角色回应了"));

    PromptBuilder builder;
    FeatureFlags flags;
    flags.enableJsonOutput = false;
    flags.enableEmote = false;
    builder.setFlags(flags);
    const std::string followUp = builder.buildChatMl(
        "然后呢？", noHits(), nullptr, &dialogue, "平静");
    std::cout << "follow-up prompt tail:\n" << followUp << "\n";
    expectTrue("follow_up_has_summary", contains(followUp, "【历史摘要】"));

    std::cout << "===== 3. Cache invalidates on memory change =====\n";
    IntelligentCache cache(8, cachePath);
    MemoryBank cacheBank("cache_npc", "testdata");
    cacheBank.clear();
    MockLlmEngine mock;
    mock.setStreamDelay(std::chrono::milliseconds(0));
    PromptBuilder cacheBuilder;
    ResponseGenerator generator(7, &mock, cacheBuilder);
    generator.setCache(&cache);
    generator.setMemoryBank(&cacheBank);

    const ResponseGenerator::GenerateResult first =
        generator.generateWithContext("你好", noHits());
    const ResponseGenerator::GenerateResult second =
        generator.generateWithContext("你好", noHits());
    std::cout << "first mode=" << static_cast<int>(first.mode)
              << " second mode=" << static_cast<int>(second.mode) << "\n";
    expectTrue("second_is_cache",
               second.mode == ResponseGenerator::GenerateMode::Cache);

    cacheBank.appendMemory("user", "玩家刚刚说了新的秘密", "平静");
    const ResponseGenerator::GenerateResult third =
        generator.generateWithContext("你好", noHits());
    std::cout << "third mode=" << static_cast<int>(third.mode) << "\n";
    expectTrue("memory_change_bypasses_cache",
               third.mode != ResponseGenerator::GenerateMode::Cache);

    std::filesystem::remove(cachePath);

    if (g_failed != 0) {
        std::cout << "stage27 memory context: FAIL count=" << g_failed << "\n";
        return 1;
    }
    std::cout << "stage27 memory context: PASS\n";
    return 0;
}
