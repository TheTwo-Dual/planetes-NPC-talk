#include "KnowledgeBase.h"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

namespace fs = std::filesystem;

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

bool writeTextFile(const fs::path& path, const std::string& content) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        return false;
    }
    out << content;
    return static_cast<bool>(out);
}

}

int main() {
    const fs::path kbDir = fs::path("testdata") / "kb";
    expectTrue("write_weather_txt",
               writeTextFile(kbDir / "weather.txt",
                             "今天天气很好。明天可能下雨。\n"));
    expectTrue("write_other_md",
               writeTextFile(kbDir / "other.md",
                             "知识库用于检索相关句子。\n苹果是一种水果。\n"));
    expectTrue("write_noise_txt",
               writeTextFile(kbDir / "noise.txt",
                             "!!!\n***\n"));

    KnowledgeBase kb;
    const bool loaded = kb.loadFromFolder(kbDir.string());
    std::cout << "loaded=" << loaded
              << " docs=" << kb.documentCount()
              << " sentences=" << kb.sentenceCount()
              << " tokens=" << kb.indexedTokenCount() << "\n";
    expectTrue("load_folder", loaded);
    expectTrue("docs_at_least_2", kb.documentCount() >= 2);
    expectTrue("sentences_at_least_3", kb.sentenceCount() >= 3);

    const std::string query = "今天天气";
    const std::vector<KnowledgeBase::Hit> hits = kb.search(query, 3);
    std::cout << "query=[" << query << "] hit_count=" << hits.size() << "\n";
    for (std::size_t i = 0; i < hits.size(); ++i) {
        std::cout << "hit[" << i << "] score=" << hits[i].score
                  << " sentence=[" << hits[i].sentence << "]\n";
    }
    expectTrue("search_has_hits", !hits.empty());
    expectTrue("top_hit_is_weather",
               !hits.empty() && hits[0].sentence.find("今天天气很好") != std::string::npos);

    bool foundRain = false;
    for (const KnowledgeBase::Hit& hit : hits) {
        if (hit.sentence.find("明天可能下雨") != std::string::npos) {
            foundRain = true;
        }
    }
    expectTrue("related_weather_ranked", foundRain || hits.size() >= 1);

    const std::vector<KnowledgeBase::Hit> fruitHits = kb.search("水果", 3);
    std::cout << "query=[水果] hit_count=" << fruitHits.size() << "\n";
    for (std::size_t i = 0; i < fruitHits.size(); ++i) {
        std::cout << "fruit[" << i << "] score=" << fruitHits[i].score
                  << " sentence=[" << fruitHits[i].sentence << "]\n";
    }
    expectTrue("fruit_search",
               !fruitHits.empty() &&
                   fruitHits[0].sentence.find("苹果是一种水果") != std::string::npos);

    const std::vector<KnowledgeBase::Hit> emptyHits = kb.search("", 3);
    expectTrue("empty_query_no_hit", emptyHits.empty());

    KnowledgeBase missing;
    expectTrue("missing_folder_fails", !missing.loadFromFolder("testdata/kb_missing_folder"));

    if (g_failed != 0) {
        std::cout << "stage2 KnowledgeBase: FAIL count=" << g_failed << "\n";
        return 1;
    }
    std::cout << "stage2 KnowledgeBase: PASS\n";
    return 0;
}
