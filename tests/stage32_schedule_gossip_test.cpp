#include "MemoryBank.h"
#include "MemoryFacts.h"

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

bool contains(const std::string& haystack, const std::string& needle) {
    return haystack.find(needle) != std::string::npos;
}

const MemoryFacts::Fact* firstFact(const std::vector<MemoryFacts::Fact>& facts,
                                   const std::string& predicate) {
    for (std::size_t i = 0; i < facts.size(); ++i) {
        if (facts[i].predicate == predicate) {
            return &facts[i];
        }
    }
    return nullptr;
}

}  // namespace

int main() {
    const std::string dir = "testdata/stage32";
    std::filesystem::create_directories(dir);

    std::cout << "===== 1. Schedule dispatch =====\n";
    MemoryBank scheduleBank("stage32schedule", dir);
    scheduleBank.clear();
    expectTrue("schedule_add",
               scheduleBank.addSchedule(3, "去市集买铁", "第3天清晨", "市集", 0.7));
    expectTrue("schedule_add_late",
               scheduleBank.addSchedule(5, "去酒馆听消息", "第5天夜晚", "酒馆", 0.5));
    expectTrue("schedule_not_due", scheduleBank.advanceSchedule(2, true).empty());
    const std::vector<MemoryBank::MemoryEvent> first =
        scheduleBank.advanceSchedule(3, false);
    expectTrue("schedule_due", first.size() == 1);
    expectTrue("schedule_event_type",
               !first.empty() && first[0].eventType == "schedule");
    expectTrue("schedule_absent_note",
               !first.empty() && contains(first[0].text, "玩家不在场"));
    expectTrue("schedule_location", !first.empty() && first[0].location == "市集");
    expectTrue("schedule_no_duplicate",
               scheduleBank.advanceSchedule(4, true).empty());
    expectTrue("schedule_second", scheduleBank.advanceSchedule(5, true).size() == 1);

    const std::vector<MemoryBank::ScheduleEntry> entries =
        scheduleBank.scheduleEntries();
    expectTrue("schedule_entry_count", entries.size() == 2);
    expectTrue("schedule_entries_fired",
               entries.size() == 2 && entries[0].fired && entries[1].fired);

    MemoryBank reloadedSchedule("stage32schedule", dir);
    expectTrue("schedule_reload", reloadedSchedule.load());
    const std::vector<MemoryBank::ScheduleEntry> reloadedEntries =
        reloadedSchedule.scheduleEntries();
    expectTrue("schedule_reload_fired",
               reloadedEntries.size() == 2 && reloadedEntries[0].fired &&
                   reloadedEntries[1].fired);

    std::cout << "===== 2. Gossip chain =====\n";
    MemoryBank a("stage32a", dir);
    a.clear();
    expectTrue("gossip_origin_write",
               a.recordOverheard("chief", "北坡的墙是龙撞塌的", "北坡的墙",
                                 "第2天黄昏", "村口", 0.8));
    const std::vector<MemoryFacts::Fact> aFacts =
        a.searchFacts("北坡的墙", 4, false);
    const MemoryFacts::Fact* originFact = firstFact(aFacts, "knowledge");
    expectTrue("gossip_origin_fact", originFact != nullptr);
    expectTrue("gossip_origin_hops", originFact != nullptr && originFact->hops == 1);
    expectTrue("gossip_origin_from",
               originFact != nullptr && originFact->heardFrom == "chief");

    MemoryBank b("stage32b", dir);
    b.clear();
    expectTrue("gossip_hop_two",
               originFact != nullptr && b.hearGossip(*originFact, "老周", 0.75, 3));
    const std::vector<MemoryFacts::Fact> bFacts =
        b.searchFacts("北坡的墙", 4, false);
    const MemoryFacts::Fact* hopTwo = firstFact(bFacts, "knowledge");
    expectTrue("gossip_hop_two_fact", hopTwo != nullptr);
    expectTrue("gossip_hop_two_hops", hopTwo != nullptr && hopTwo->hops == 2);
    expectTrue("gossip_hop_two_from",
               hopTwo != nullptr && hopTwo->heardFrom == "老周");
    expectTrue("gossip_hop_two_origin",
               hopTwo != nullptr && hopTwo->origin == "chief");
    expectTrue("gossip_hop_two_confidence",
               hopTwo != nullptr && hopTwo->confidence < 0.61);
    expectTrue("gossip_hop_two_text",
               hopTwo != nullptr && contains(hopTwo->text, "你听老周说："));
    expectTrue("gossip_no_nested_attribution",
               hopTwo != nullptr && !contains(hopTwo->text, "你听chief说"));
    expectTrue("gossip_duplicate",
               hopTwo != nullptr && !b.hearGossip(*hopTwo, "老周", 0.75, 3));

    MemoryBank c("stage32c", dir);
    c.clear();
    expectTrue("gossip_hop_three",
               hopTwo != nullptr && c.hearGossip(*hopTwo, "阿澈", 0.75, 3));
    const std::vector<MemoryFacts::Fact> cFacts =
        c.searchFacts("北坡的墙", 4, false);
    const MemoryFacts::Fact* hopThree = firstFact(cFacts, "knowledge");
    expectTrue("gossip_hop_three_hops", hopThree != nullptr && hopThree->hops == 3);
    expectTrue("gossip_hop_three_from",
               hopThree != nullptr && hopThree->heardFrom == "阿澈");

    MemoryBank d("stage32d", dir);
    d.clear();
    expectTrue("gossip_max_hops",
               hopThree != nullptr && !d.hearGossip(*hopThree, "旅人", 0.75, 3));

    MemoryBank chief("chief", dir);
    chief.clear();
    expectTrue("gossip_no_return_to_origin",
               hopTwo != nullptr && !chief.hearGossip(*hopTwo, "老周", 0.75, 3));

    std::cout << "===== 3. Legacy fact format =====\n";
    const std::string legacyDir = dir + "/legacy";
    std::filesystem::create_directories(legacyDir);
    {
        std::ofstream out((legacyDir + "/memory_facts_legacy.txt").c_str(),
                          std::ios::trunc);
        out << "player|identity|旅人|witnessed|active|0.90|0.60|1|第1天|村口|你是旅人\n";
    }
    MemoryFacts legacy("legacy", legacyDir);
    expectTrue("legacy_load", legacy.load());
    const std::vector<MemoryFacts::Fact> legacyFacts =
        legacy.search("", 4, false);
    expectTrue("legacy_size", legacyFacts.size() == 1);
    expectTrue("legacy_defaults",
               !legacyFacts.empty() && legacyFacts[0].hops == 0 &&
                   legacyFacts[0].origin.empty() &&
                   legacyFacts[0].heardFrom.empty());
    expectTrue("legacy_flush", legacy.flush());
    MemoryFacts legacyReloaded("legacy", legacyDir);
    expectTrue("legacy_reload", legacyReloaded.load());
    expectTrue("legacy_reload_size", legacyReloaded.size() == 1);

    std::cout << "===== 4. Gossip persistence =====\n";
    expectTrue("gossip_flush", b.flush());
    MemoryBank reloadedB("stage32b", dir);
    expectTrue("gossip_reload", reloadedB.load());
    const std::vector<MemoryFacts::Fact> reloadedFacts =
        reloadedB.searchFacts("北坡的墙", 4, false);
    const MemoryFacts::Fact* reloadedHop = firstFact(reloadedFacts, "knowledge");
    expectTrue("gossip_reload_fact", reloadedHop != nullptr);
    expectTrue("gossip_reload_provenance",
               reloadedHop != nullptr && reloadedHop->origin == "chief" &&
                   reloadedHop->heardFrom == "老周" && reloadedHop->hops == 2);

    std::cout << "===== 5. Newline-safe event persistence =====\n";
    MemoryBank newlineBank("stage32newline", dir);
    newlineBank.clear();
    MemoryBank::MemoryEvent multiline;
    multiline.text = "assistant: 第一行\n第二行";
    multiline.speakerId = "assistant";
    multiline.eventType = "dialogue";
    expectTrue("newline_append", newlineBank.appendEvent(multiline));
    expectTrue("newline_flush", newlineBank.flush());
    MemoryBank newlineReloaded("stage32newline", dir);
    expectTrue("newline_reload", newlineReloaded.load());
    expectTrue("newline_one_record", newlineReloaded.size() == 1);
    expectTrue("newline_flattened",
               newlineReloaded.size() == 1 &&
                   !contains(newlineReloaded.recordText(0), "\n") &&
                   contains(newlineReloaded.recordText(0), "第一行 第二行"));

    std::cout << "===== 6. Rebuild empty layer files =====\n";
    MemoryBank layerBank("stage32layers", dir);
    layerBank.clear();
    MemoryBank::MemoryEvent layerEvent;
    layerEvent.text = "assistant: 炉火还旺着";
    layerEvent.speakerId = "assistant";
    layerEvent.eventType = "dialogue";
    expectTrue("layer_append", layerBank.appendEvent(layerEvent));
    expectTrue("layer_flush", layerBank.flush());
    {
        std::ofstream hot((dir + "/memory_bank_stage32layers.hot.txt").c_str(),
                          std::ios::trunc);
        std::ofstream warm((dir + "/memory_bank_stage32layers.warm.txt").c_str(),
                           std::ios::trunc);
        std::ofstream cold((dir + "/memory_bank_stage32layers.cold.txt").c_str(),
                           std::ios::trunc);
    }
    MemoryBank layerReloaded("stage32layers", dir);
    expectTrue("layer_reload", layerReloaded.load());
    expectTrue("layer_records", layerReloaded.size() == 1);
    expectTrue("layer_rebuilt",
               layerReloaded.search("炉火", 1).size() == 1);

    if (g_failed != 0) {
        std::cout << "stage32 schedule/gossip: FAIL count=" << g_failed << "\n";
        return 1;
    }
    std::cout << "stage32 schedule/gossip: PASS\n";
    return 0;
}
