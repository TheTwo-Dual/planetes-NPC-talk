#include "Lorebook.h"

#include <fstream>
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

}

int main() {
    Lorebook book;
    book.addEntry("魔法", "本村西边有一座魔法学院，学徒靠念咒点燃灯火。");
    book.addEntry("铁匠铺", "铁匠铺在村口，专门给马钉蹄铁。");
    expectTrue("size_two", book.size() == 2);

    const std::vector<Lorebook::Match> magicHits = book.match("这里的魔法怎么用？");
    expectTrue("magic_hit", magicHits.size() == 1);
    expectTrue("magic_keyword", !magicHits.empty() && magicHits[0].keyword == "魔法");
    expectTrue("magic_lore",
               !magicHits.empty() &&
                   magicHits[0].lore.find("魔法学院") != std::string::npos);

    const std::string formatted = book.formatMatches("这里的魔法怎么用？");
    std::cout << "formatted=[" << formatted << "]\n";
    expectTrue("formatted_header", formatted.find("【世界设定】") != std::string::npos);
    expectTrue("formatted_body", formatted.find("魔法学院") != std::string::npos);

    expectTrue("no_hit_on_weather", book.match("今天天气很好").empty());
    expectTrue("no_format_on_miss", book.formatMatches("今天天气很好").empty());

    const std::vector<Lorebook::Match> both =
        book.match("铁匠铺那边会教魔法吗？");
    expectTrue("two_keywords", both.size() == 2);

    book.addEntry("", "ignored");
    book.addEntry("空设定", "");
    expectTrue("empty_ignored", book.size() == 2);

    const std::string path = "testdata/lorebook.txt";
    expectTrue("save_ok", book.saveToFile(path));
    Lorebook loaded;
    expectTrue("load_ok", loaded.loadFromFile(path));
    expectTrue("reload_size", loaded.size() == 2);
    expectTrue("reload_magic",
               loaded.formatMatches("学魔法").find("魔法学院") != std::string::npos);

    if (g_failed != 0) {
        std::cout << "stage8 Lorebook: FAIL count=" << g_failed << "\n";
        return 1;
    }
    std::cout << "stage8 Lorebook: PASS\n";
    return 0;
}
