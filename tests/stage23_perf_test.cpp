#include "KnowledgeBase.h"
#include "MemoryBank.h"
#include "PromptBuilder.h"
#include "Tokenizer.h"

#include <chrono>
#include <filesystem>
#include <fstream>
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

std::string repeatText(const std::string& unit, int n) {
    std::string out;
    out.reserve(unit.size() * static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i) {
        out += unit;
    }
    return out;
}

}

int main() {
    std::filesystem::create_directories("testdata/stage23");
    std::filesystem::create_directories("testdata/stage23/kb");

    std::cout << "===== 1. tokenize cache: same string only once =====\n";
    const std::string longInput = repeatText("铁匠铺炉火整夜烧着，村里人都来打听碎星剑。", 40);
    Tokenizer::resetTokenizeCallCount();
    PromptBuilder::resetTokenEstimateCache();
    const auto tokenizeBegin = std::chrono::steady_clock::now();
    const int firstTokens = PromptBuilder::estimateTokens(longInput);
    const auto afterFirst = std::chrono::steady_clock::now();
    const int secondTokens = PromptBuilder::estimateTokens(longInput);
    const auto afterSecond = std::chrono::steady_clock::now();
    const auto firstUs = std::chrono::duration_cast<std::chrono::microseconds>(
                             afterFirst - tokenizeBegin)
                             .count();
    const auto cachedUs = std::chrono::duration_cast<std::chrono::microseconds>(
                              afterSecond - afterFirst)
                              .count();
    std::cout << "tokenize calls=" << Tokenizer::tokenizeCallCount()
              << " cacheHits=" << PromptBuilder::tokenEstimateCacheHits()
              << " tokens=" << firstTokens << "\n";
    std::cout << "estimate first_us=" << firstUs << " cached_us=" << cachedUs << "\n";
    expectTrue("tokenize_once", Tokenizer::tokenizeCallCount() == 1);
    expectTrue("estimate_same", firstTokens == secondTokens);
    expectTrue("estimate_cache_hit", PromptBuilder::tokenEstimateCacheHits() >= 1);
    expectTrue("estimate_positive", firstTokens > 0);

    std::cout << "===== 2. KnowledgeBase inverted cache =====\n";
    {
        std::ofstream kbFile("testdata/stage23/kb/forge.txt");
        kbFile << "铁匠铺的炉火整天烧着。碎星剑由陨铁打造。村口铁匠铺还在营业。\n";
    }
    KnowledgeBase kb;
    expectTrue("kb_load", kb.loadFromFolder("testdata/stage23/kb"));
    const auto searchBegin = std::chrono::steady_clock::now();
    const std::vector<KnowledgeBase::Hit> firstHits = kb.search("碎星剑", 3);
    const auto afterSearch = std::chrono::steady_clock::now();
    expectTrue("first_search_miss", !kb.lastSearchUsedCache());
    const int lookups = kb.invertedLookupCount();
    const std::vector<KnowledgeBase::Hit> secondHits = kb.search("碎星剑", 3);
    const auto afterCachedSearch = std::chrono::steady_clock::now();
    const auto searchUs = std::chrono::duration_cast<std::chrono::microseconds>(
                              afterSearch - searchBegin)
                              .count();
    const auto searchCachedUs = std::chrono::duration_cast<std::chrono::microseconds>(
                                    afterCachedSearch - afterSearch)
                                    .count();
    std::cout << "search hits=" << firstHits.size() << " lookups=" << lookups
              << " first_us=" << searchUs << " cached_us=" << searchCachedUs << "\n";
    expectTrue("repeat_search_hit", kb.lastSearchUsedCache());
    expectTrue("lookup_unchanged", kb.invertedLookupCount() == lookups);
    expectTrue("search_same_size", firstHits.size() == secondHits.size());
    expectTrue("search_has_hit", !firstHits.empty());
    if (!firstHits.empty() && !secondHits.empty()) {
        expectTrue("search_same_sentence",
                   firstHits.front().sentence == secondHits.front().sentence);
    }

    std::cout << "===== 3. Prompt lastPromptTokens + perf log =====\n";
    PromptBuilder builder;
    std::vector<KnowledgeBase::Hit> hits;
    KnowledgeBase::Hit hit;
    hit.sentence = "铁匠铺的炉火整天烧着";
    hit.source = "forge.txt";
    hit.score = 8;
    hits.push_back(hit);
    const std::string prompt = builder.buildChatMl("炉火怎么样", hits);
    std::cout << "lastPromptTokens=" << builder.lastPromptTokens()
              << " budget=" << builder.lastBudgetTotal()
              << " trimmed=" << builder.lastTrimmedEntries() << "\n";
    expectTrue("prompt_tokens_set", builder.lastPromptTokens() > 0);
    expectTrue("budget_set", builder.lastBudgetTotal() > 0);
    expectTrue("prompt_non_empty", !prompt.empty());

    std::cout << "===== 4. MemoryBank append stays on disk =====\n";
    MemoryBank bank("stage23", "testdata/stage23");
    bank.clear();
    expectTrue("append_ok", bank.appendMemory("user", "炉火太旺了"));
    expectTrue("flush_ok", bank.flush());
    std::ifstream in(bank.filePath().c_str());
    std::string line;
    bool found = false;
    while (std::getline(in, line)) {
        if (line.find("炉火太旺了") != std::string::npos) {
            found = true;
        }
    }
    expectTrue("file_has_memory", found);

    if (g_failed != 0) {
        std::cout << "stage23 perf: FAIL count=" << g_failed << "\n";
        return 1;
    }
    std::cout << "stage23 perf: PASS\n";
    return 0;
}
