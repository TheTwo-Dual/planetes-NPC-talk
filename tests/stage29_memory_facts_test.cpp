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

const MemoryFacts::Fact* findFact(const std::vector<MemoryFacts::Fact>& facts,
                                  const std::string& predicate,
                                  const std::string& object) {
    for (std::size_t i = 0; i < facts.size(); ++i) {
        if (facts[i].predicate == predicate && contains(facts[i].object, object)) {
            return &facts[i];
        }
    }
    return nullptr;
}

void extract(const std::string& user, const std::string& reply,
             std::vector<MemoryFacts::Fact>* facts) {
    facts->clear();
    MemoryFacts::extractFromTurn(user, reply, "秋收前第3天", "铁匠铺", 1, facts);
}

}  // namespace

int main() {
    const std::string dir = "testdata/stage29";
    std::filesystem::create_directories(dir);

    std::cout << "===== 0. Role cannot escape the memory directory =====\n";
    MemoryFacts traversal("../escape", dir);
    expectTrue("role_path_sanitized",
               traversal.filePath().find("/../") == std::string::npos &&
                   contains(traversal.filePath(), ".._escape"));

    std::cout << "===== 1. Rule extraction =====\n";
    std::vector<MemoryFacts::Fact> facts;
    extract("我叫阿澈，碎星剑先放你这。", "放心，我收好了。", &facts);
    const MemoryFacts::Fact* identity = findFact(facts, "identity", "阿澈");
    const MemoryFacts::Fact* stored = findFact(facts, "stored_item", "碎星剑");
    expectTrue("identity_extracted", identity != nullptr);
    expectTrue("stored_item_extracted", stored != nullptr);
    if (stored != nullptr) {
        expectTrue("stored_item_text", contains(stored->text, "碎星剑"));
        expectTrue("stored_item_source", stored->source == "witnessed");
        expectTrue("stored_item_location", stored->location == "铁匠铺");
    }

    extract("我欠你三枚银币，下个月还。", "记得。", &facts);
    const MemoryFacts::Fact* debt = findFact(facts, "debt", "三枚银币");
    expectTrue("debt_extracted", debt != nullptr);
    if (debt != nullptr) {
        expectTrue("debt_text", contains(debt->text, "三枚银币"));
        expectTrue("debt_importance", debt->importance >= 0.8);
    }

    extract("这把铁剑给你", "好剑，我收下了。", &facts);
    const MemoryFacts::Fact* item = findFact(facts, "item", "铁剑");
    expectTrue("item_extracted", item != nullptr);
    if (item != nullptr) {
        expectTrue("item_not_temporal", item->object == "铁剑");
    }

    extract("下次再给你带点好酒", "好，我等着。", &facts);
    expectTrue("promise_extracted", findFact(facts, "promise", "好酒") != nullptr);
    expectTrue("promise_not_item", findFact(facts, "item", "好酒") == nullptr);

    extract("我没有欠你钱。", "嗯。", &facts);
    expectTrue("negative_debt_ignored", findFact(facts, "debt", "钱") == nullptr);

    extract("听说北坡的墙是龙撞塌的。", "别乱说。", &facts);
    const MemoryFacts::Fact* rumor = findFact(facts, "knowledge", "北坡");
    expectTrue("rumor_extracted", rumor != nullptr);
    if (rumor != nullptr) {
        expectTrue("rumor_source", rumor->source == "rumor");
        expectTrue("rumor_low_confidence", rumor->confidence < 0.6);
    }

    std::cout << "===== 2. Store, search, status =====\n";
    MemoryFacts store("stage29npc", dir);
    store.clear();
    MemoryFacts::Fact sword;
    sword.subject = "player";
    sword.predicate = "stored_item";
    sword.object = "碎星剑";
    sword.text = "玩家把碎星剑留在你这里。";
    sword.source = "witnessed";
    sword.importance = 0.9;
    sword.turn = 1;
    expectTrue("add_sword", store.addOrUpdate(sword));

    MemoryFacts::Fact coin;
    coin.subject = "player";
    coin.predicate = "debt";
    coin.object = "三枚银币";
    coin.text = "玩家欠你三枚银币。";
    coin.source = "heard";
    coin.importance = 0.9;
    coin.turn = 2;
    expectTrue("add_debt", store.addOrUpdate(coin));

    const std::vector<MemoryFacts::Fact> swordHits = store.search("我的碎星剑呢", 3);
    expectTrue("search_sword", !swordHits.empty() &&
                                  swordHits.front().object == "碎星剑");
    const std::string prompt = store.formatForPrompt("碎星剑", 3, 200);
    expectTrue("format_has_header", contains(prompt, "【你记得】"));
    expectTrue("format_has_source", contains(prompt, "亲眼所见"));
    const std::string unrelated = store.formatForPrompt("今天天气如何", 4, 200);
    expectTrue("format_fills_unrelated",
               contains(unrelated, "碎星剑") && contains(unrelated, "三枚银币"));

    expectTrue("mark_done", store.markStatus("player", "stored_item", "碎星剑", "done"));
    expectTrue("done_not_active", store.search("碎星剑", 3, true).empty());
    expectTrue("done_visible_all", !store.search("碎星剑", 3, false).empty());

    MemoryFacts reloaded("stage29npc", dir);
    expectTrue("reload_ok", reloaded.load());
    expectTrue("reload_size", reloaded.size() == 2);

    std::cout << "===== 3. MemoryBank integration =====\n";
    MemoryBank bank("stage29bank", dir);
    bank.clear();
    expectTrue("bank_record_facts",
               bank.recordTurnFacts("这把铁剑给你", "好剑，我收下了。", "黄昏", "铁匠铺"));
    const std::vector<MemoryFacts::Fact> bankFacts = bank.searchFacts("铁剑", 3, true);
    expectTrue("bank_search_fact", !bankFacts.empty() &&
                                      bankFacts.front().predicate == "item");
    expectTrue("bank_format_fact", contains(bank.formatFacts("铁剑", 3, 160), "铁剑"));

    if (g_failed != 0) {
        std::cout << "stage29 memory facts: FAIL count=" << g_failed << "\n";
        return 1;
    }
    std::cout << "stage29 memory facts: PASS\n";
    return 0;
}
