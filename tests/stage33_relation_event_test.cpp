#include "MemoryBank.h"
#include "MemoryFacts.h"

#include <filesystem>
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

const MemoryFacts::Fact* findPredicate(const std::vector<MemoryFacts::Fact>& facts,
                                       const std::string& predicate) {
    for (std::size_t i = 0; i < facts.size(); ++i) {
        if (facts[i].predicate == predicate) {
            return &facts[i];
        }
    }
    return nullptr;
}

std::size_t countPredicate(const std::vector<MemoryFacts::Fact>& facts,
                           const std::string& predicate) {
    std::size_t count = 0;
    for (std::size_t i = 0; i < facts.size(); ++i) {
        if (facts[i].predicate == predicate) {
            ++count;
        }
    }
    return count;
}

bool hasEventType(const std::vector<MemoryBank::Hit>& hits,
                  const std::string& eventType) {
    for (std::size_t i = 0; i < hits.size(); ++i) {
        if (hits[i].eventType == eventType) {
            return true;
        }
    }
    return false;
}

}  // namespace

int main() {
    const std::string dir = "testdata/stage33";
    std::filesystem::create_directories(dir);

    MemoryBank bank("stage33npc", dir);
    bank.clear();

    expectTrue("help_event",
               bank.recordRelationshipEvent("npc:mayor", "help", "修屋顶", 0.7));
    expectTrue("help_trust", bank.relation("npc:mayor").trust == 1);
    const std::vector<MemoryBank::Hit> helpHits = bank.search("help", 8);
    expectTrue("help_event_type", hasEventType(helpHits, "relation"));
    const std::vector<MemoryFacts::Fact> helpFacts =
        bank.searchFacts("", 16, false);
    const MemoryFacts::Fact* helpFact = findPredicate(helpFacts, "relation_event");
    expectTrue("help_fact", helpFact != nullptr);
    expectTrue("help_fact_text",
               helpFact != nullptr && contains(helpFact->text, "对npc:mayor：help：修屋顶"));

    expectTrue("betray_event",
               bank.recordRelationshipEvent("npc:mayor", "betray", "泄密", 0.8));
    expectTrue("betray_trust", bank.relation("npc:mayor").trust == -1);
    expectTrue("betray_grudge", bank.relation("npc:mayor").grudge == 1);

    expectTrue("apology_event",
               bank.recordRelationshipEvent("npc:mayor", "apologize", "道歉", 0.4));
    expectTrue("apology_grudge", bank.relation("npc:mayor").grudge == 0);

    expectTrue("owe_event",
               bank.recordRelationshipEvent("npc:mayor", "owe", "欠人情", 0.5));
    expectTrue("owe_debt", bank.relation("npc:mayor").debt == 1);
    expectTrue("repay_event",
               bank.recordRelationshipEvent("npc:mayor", "repay", "还人情", 0.5));
    expectTrue("repay_debt", bank.relation("npc:mayor").debt == 0);
    const std::vector<MemoryFacts::Fact> allFacts =
        bank.searchFacts("", 16, false);
    expectTrue("relation_fact_count", countPredicate(allFacts, "relation_event") == 5);

    expectTrue("flush", bank.flush());
    MemoryBank reloaded("stage33npc", dir);
    expectTrue("reload", reloaded.load());
    expectTrue("reload_trust", reloaded.relation("npc:mayor").trust == -1);
    const std::vector<MemoryFacts::Fact> reloadedFacts =
        reloaded.searchFacts("", 16, false);
    const MemoryFacts::Fact* reloadedEvent =
        findPredicate(reloadedFacts, "relation_event");
    expectTrue("reload_event", reloadedEvent != nullptr);
    expectTrue("reload_event_source",
               reloadedEvent != nullptr && reloadedEvent->source == "witnessed");

    if (g_failed != 0) {
        std::cout << "stage33 relation event: FAIL count=" << g_failed << "\n";
        return 1;
    }
    std::cout << "stage33 relation event: PASS\n";
    return 0;
}
