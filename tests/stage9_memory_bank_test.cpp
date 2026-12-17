#include "MemoryBank.h"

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

}

int main() {
    MemoryBank mayor("mayor", "testdata");
    MemoryBank smith("blacksmith", "testdata");
    mayor.clear();
    smith.clear();
    expectTrue("mayor_file",
               mayor.filePath().find("memory_bank_mayor.txt") != std::string::npos);
    expectTrue("smith_file",
               smith.filePath().find("memory_bank_blacksmith.txt") != std::string::npos);
    expectTrue("roles_isolated_paths", mayor.filePath() != smith.filePath());

    expectTrue("append_mayor",
               mayor.appendMemory("mayor", "玩家给铁剑起名叫碎星"));
    expectTrue("wrong_role_rejected",
               !mayor.appendMemory("blacksmith", "这段不该进村长记忆"));
    expectTrue("mayor_size_1", mayor.size() == 1);

    const std::vector<MemoryBank::Hit> mayorHits = mayor.search("碎星");
    std::cout << "mayor hits=" << mayorHits.size() << "\n";
    if (!mayorHits.empty()) {
        std::cout << "mayor[0]=[" << mayorHits[0].text << "] score=" << mayorHits[0].score
                  << "\n";
    }
    expectTrue("mayor_finds_star_sword",
               !mayorHits.empty() &&
                   mayorHits[0].text.find("碎星") != std::string::npos);

    const std::vector<MemoryBank::Hit> smithHits = smith.search("碎星");
    expectTrue("smith_cannot_see_mayor", smithHits.empty());
    expectTrue("smith_size_0", smith.size() == 0);

    expectTrue("smith_own_memory",
               smith.appendMemory("铁匠铺里有一把未完工的钢锤"));
    expectTrue("mayor_cannot_see_smith",
               mayor.search("钢锤").empty());
    expectTrue("smith_finds_own",
               !smith.search("钢锤").empty());

    MemoryBank reloaded("mayor", "testdata");
    expectTrue("reload_ok", reloaded.load());
    expectTrue("reload_size", reloaded.size() == 1);
    expectTrue("reload_search",
               !reloaded.search("铁剑").empty());

    const MemoryBank::ToolCall found = MemoryBank::parseSearchMemory(
        "我先查一下。{\"action\": \"search_memory\", \"query\": \"碎星\"}");
    expectTrue("parse_found", found.found);
    expectTrue("parse_action", found.action == "search_memory");
    expectTrue("parse_query", found.query == "碎星");

    const MemoryBank::ToolCall missing =
        MemoryBank::parseSearchMemory("今天天气很好，不需要工具。");
    expectTrue("parse_miss", !missing.found);

    const MemoryBank::ToolCall other = MemoryBank::parseSearchMemory(
        "{\"action\": \"open_door\", \"query\": \"碎星\"}");
    expectTrue("parse_ignores_other_action", !other.found);

    if (g_failed != 0) {
        std::cout << "stage9 MemoryBank: FAIL count=" << g_failed << "\n";
        return 1;
    }
    std::cout << "stage9 MemoryBank: PASS\n";
    return 0;
}
