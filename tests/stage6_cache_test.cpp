#include "IntelligentCache.h"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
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

void writeFile(const std::string& path, const std::string& text) {
    std::ofstream out(path.c_str(), std::ios::binary | std::ios::trunc);
    out << text;
}

}

int main() {
    std::filesystem::create_directories("testdata");
    const std::string path = "testdata/stage6_cache.dat";
    IntelligentCache cache(2, path);
    std::ostringstream hits;
    cache.setHitStream(&hits);

    expectTrue("normalize_trim_lower",
               IntelligentCache::normalize("  Hello World  ") == "hello world");
    expectTrue("normalize_keeps_cjk",
               IntelligentCache::normalize("  今天天气  ") == "今天天气");

    IntelligentCache::LookupResult miss = cache.lookup("今天天气");
    expectTrue("first_lookup_miss", !miss.hit);
    expectTrue("no_hit_log_on_miss", hits.str().empty());

    cache.store("  今天天气  ", "今天天气很好");
    IntelligentCache::LookupResult hit = cache.lookup("今天天气");
    std::cout << "hit_log=[" << hits.str() << "]";
    expectTrue("second_lookup_hit", hit.hit && hit.value == "今天天气很好");
    expectTrue("hit_message", hits.str().find("[缓存命中]") != std::string::npos);

    hits.str("");
    hits.clear();
    IntelligentCache::LookupResult sameQuestion = cache.lookup("今天天气");
    std::cout << "repeat_log=[" << hits.str() << "]";
    expectTrue("repeat_same_question_hit",
               sameQuestion.hit && sameQuestion.value == "今天天气很好");

    cache.store("苹果", "苹果是一种水果");
    expectTrue("size_two", cache.size() == 2);
    cache.store("香蕉", "香蕉富含钾元素");
    expectTrue("lru_evicts_oldest", cache.size() == 2);
    expectTrue("evicted_weather", !cache.lookup("今天天气").hit);
    expectTrue("kept_recent_apple", cache.lookup("苹果").hit);
    expectTrue("kept_banana", cache.lookup("香蕉").hit);

    expectTrue("save_ok", cache.saveToFile());

    IntelligentCache reloaded(100, path);
    expectTrue("load_ok", reloaded.loadFromFile());
    expectTrue("reload_size", reloaded.size() == 2);
    IntelligentCache::LookupResult reApple = reloaded.lookup("苹果");
    IntelligentCache::LookupResult reBanana = reloaded.lookup("香蕉");
    std::cout << "reloaded apple=[" << reApple.value << "] banana=[" << reBanana.value << "]\n";
    expectTrue("reload_apple", reApple.hit && reApple.value == "苹果是一种水果");
    expectTrue("reload_banana", reBanana.hit && reBanana.value == "香蕉富含钾元素");

    cache.store("苹果", "更新后的苹果回答");
    expectTrue("update_existing", cache.lookup("苹果").value == "更新后的苹果回答");

    cache.store("", "ignore-empty-key");
    cache.store("空值", "");
    expectTrue("empty_ignored", cache.lookup("空值").hit == false);

    std::cout << "===== Corrupt cache limits =====\n";
    const std::string badCountPath = "testdata/stage6_cache_bad_count.dat";
    writeFile(badCountPath, "EDAI_CACHE_V1\n999999999\n");
    IntelligentCache badCount(100, badCountPath);
    expectTrue("bad_count_rejected", !badCount.loadFromFile());

    const std::string badKeyPath = "testdata/stage6_cache_bad_key.dat";
    writeFile(badKeyPath, "EDAI_CACHE_V1\n1\n999999999\n");
    IntelligentCache badKey(100, badKeyPath);
    expectTrue("bad_key_length_rejected", !badKey.loadFromFile());

    const std::string badValuePath = "testdata/stage6_cache_bad_value.dat";
    writeFile(badValuePath, "EDAI_CACHE_V1\n1\n3\nabc\n999999999\n");
    IntelligentCache badValue(100, badValuePath);
    expectTrue("bad_value_length_rejected", !badValue.loadFromFile());

    if (g_failed != 0) {
        std::cout << "stage6 IntelligentCache: FAIL count=" << g_failed << "\n";
        return 1;
    }
    std::cout << "stage6 IntelligentCache: PASS\n";
    return 0;
}
