#include "MemoryBank.h"
#include "MemoryFacts.h"
#include "RelationshipBook.h"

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

const MemoryFacts::Fact* findFact(const std::vector<MemoryFacts::Fact>& facts,
                                  const std::string& predicate,
                                  const std::string& object) {
    for (std::size_t i = 0; i < facts.size(); ++i) {
        if (facts[i].predicate == predicate && facts[i].object == object) {
            return &facts[i];
        }
    }
    return nullptr;
}

MemoryFacts::Fact makeFact(const std::string& predicate, const std::string& object,
                           const std::string& source, int turn) {
    MemoryFacts::Fact fact;
    fact.subject = "player";
    fact.predicate = predicate;
    fact.object = object;
    fact.text = "事实：" + object;
    fact.source = source;
    fact.turn = turn;
    return fact;
}

}  // namespace

int main() {
    const std::string dir = "testdata/stage30";
    std::filesystem::create_directories(dir);

    std::cout << "===== 0. Role cannot escape the relationship directory =====\n";
    RelationshipBook traversal("../escape", dir);
    expectTrue("role_path_sanitized",
               traversal.filePath().find("/../") == std::string::npos &&
                   contains(traversal.filePath(), ".._escape"));

    std::cout << "===== 1. Relationship ledger =====\n";
    RelationshipBook relations("stage30npc", dir);
    relations.clear();
    expectTrue("adjust_ok", relations.adjust("player", 2, 1, 0, "他帮过我", 3));
    const RelationshipBook::Relation adjusted = relations.get("player");
    expectTrue("adjust_trust", adjusted.trust == 2);
    expectTrue("adjust_debt", adjusted.debt == 1);
    const std::string relationPrompt = relations.formatForPrompt("player", 120);
    expectTrue("relation_header", contains(relationPrompt, "【你对玩家的关系】"));
    expectTrue("relation_trust", contains(relationPrompt, "信任+2"));
    expectTrue("relation_debt", contains(relationPrompt, "人情债 1"));

    RelationshipBook reloaded("stage30npc", dir);
    expectTrue("relation_reload", reloaded.load());
    expectTrue("relation_reload_value", reloaded.get("player").trust == 2);

    relations.clear();
    expectTrue("positive_turn", relations.applyTurn("谢谢你救了我", "不用谢。", 1));
    expectTrue("positive_trust", relations.get("player").trust == 1);
    expectTrue("negative_turn", relations.applyTurn("你骗了我", "我没有。", 2));
    expectTrue("negative_trust", relations.get("player").trust == -1);
    expectTrue("negative_grudge", relations.get("player").grudge == 1);
    expectTrue("apology_turn", relations.applyTurn("对不起", "算了。", 3));
    expectTrue("apology_grudge", relations.get("player").grudge == 0);
    expectTrue("favor_turn", relations.applyTurn("算我欠你一次", "记住就好。", 4));
    expectTrue("favor_debt", relations.get("player").debt == 1);
    expectTrue("repay_turn", relations.applyTurn("我还你", "好。", 5));
    expectTrue("repay_debt", relations.get("player").debt == 0);
    const int grudgeBefore = relations.get("player").grudge;
    expectTrue("polite_no_grudge", relations.applyTurn("谢谢你", "不要客气。", 6));
    expectTrue("polite_no_grudge_value", relations.get("player").grudge == grudgeBefore);

    std::cout << "===== 2. MemoryBank integration =====\n";
    MemoryBank bank("stage30bank", dir);
    bank.clear();
    expectTrue("bank_observe", bank.observePlayerTurn("谢谢你救了我"));
    MemoryBank::MemoryEvent event;
    event.text = "玩家来到铁匠铺";
    event.speakerId = "player";
    event.eventType = "event";
    expectTrue("bank_event", bank.appendEvent(event));
    expectTrue("bank_turn", bank.recordTurnFacts("这把铁剑给你", "好剑，我收下了。",
                                                "黄昏", "铁匠铺"));
    expectTrue("bank_trust", bank.relation("player").trust == 1);
    expectTrue("bank_relation_prompt",
               contains(bank.formatRelations("player", 120), "信任+1"));

    std::cout << "===== 3. Fact conflict =====\n";
    MemoryFacts facts("stage30facts", dir);
    facts.clear();
    expectTrue("add_identity_old",
               facts.addOrUpdate(makeFact("identity", "阿澈", "heard", 1)));
    expectTrue("add_identity_new",
               facts.addOrUpdate(makeFact("identity", "阿岚", "heard", 2)));
    const std::vector<MemoryFacts::Fact> all = facts.search("", 16, false);
    const MemoryFacts::Fact* oldIdentity = findFact(all, "identity", "阿澈");
    const MemoryFacts::Fact* newIdentity = findFact(all, "identity", "阿岚");
    expectTrue("old_identity_kept", oldIdentity != nullptr);
    expectTrue("old_identity_superseded",
               oldIdentity != nullptr && oldIdentity->status == "superseded");
    expectTrue("new_identity_active",
               newIdentity != nullptr && newIdentity->status == "active");

    expectTrue("add_rumor",
               facts.addOrUpdate(makeFact("identity", "阿鬼", "rumor", 3)));
    const std::vector<MemoryFacts::Fact> afterRumor = facts.search("", 16, false);
    const MemoryFacts::Fact* activeIdentity = findFact(afterRumor, "identity", "阿岚");
    const MemoryFacts::Fact* rumorIdentity = findFact(afterRumor, "identity", "阿鬼");
    expectTrue("rumor_kept", rumorIdentity != nullptr);
    expectTrue("rumor_does_not_supersede",
               activeIdentity != nullptr && activeIdentity->status == "active");

    std::cout << "===== 4. Periodic impression =====\n";
    MemoryBank impressionBank("stage30impression", dir);
    impressionBank.clear();
    expectTrue("impression_observe",
               impressionBank.observePlayerTurn("谢谢你救了我"));
    for (int i = 1; i <= 10; ++i) {
        MemoryBank::MemoryEvent loopEvent;
        loopEvent.text = "第 " + std::to_string(i) + " 次交谈";
        loopEvent.speakerId = "player";
        loopEvent.eventType = "event";
        impressionBank.appendEvent(loopEvent);
    }
    expectTrue("impression_turn",
               impressionBank.recordTurnFacts("谢谢你救了我", "不用谢。", "黄昏",
                                               "铁匠铺"));
    const std::vector<MemoryFacts::Fact> impressionFacts =
        impressionBank.searchFacts("", 32, false);
    const MemoryFacts::Fact* impression = findFact(impressionFacts, "impression", "player");
    expectTrue("impression_written", impression != nullptr);
    expectTrue("impression_text",
               impression != nullptr && contains(impression->text, "可以信任"));

    if (g_failed != 0) {
        std::cout << "stage30 relationship: FAIL count=" << g_failed << "\n";
        return 1;
    }
    std::cout << "stage30 relationship: PASS\n";
    return 0;
}
