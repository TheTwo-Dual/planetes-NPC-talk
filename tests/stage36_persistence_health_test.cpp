#include "MemoryBank.h"
#include "MemoryFacts.h"

#include <filesystem>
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

}  // namespace

int main() {
    const std::string dir = "testdata/stage36";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);

    // Make the "directory" a regular file so every atomic write fails.
    const std::string blocked = dir + "/blocked";
    {
        std::ofstream out(blocked.c_str());
        out << "not a directory\n";
    }

    MemoryFacts::Fact fact;
    fact.subject = "player";
    fact.predicate = "identity";
    fact.object = "tester";
    fact.text = "玩家自称 tester";

    MemoryFacts facts("role", blocked);
    expectTrue("facts_write_fails", !facts.addOrUpdate(fact));
    expectTrue("facts_last_write_failed", facts.lastWriteFailed());

    MemoryBank bank("role", blocked);
    expectTrue("bank_starts_healthy", bank.persistenceHealthy());
    expectTrue("bank_add_fact_fails", !bank.addFact(fact));
    expectTrue("bank_reports_degraded", !bank.persistenceHealthy());

    std::cout << (g_failed == 0 ? "stage36 persistence health: PASS\n"
                                : "stage36 persistence health: FAIL\n");
    return g_failed == 0 ? 0 : 1;
}
