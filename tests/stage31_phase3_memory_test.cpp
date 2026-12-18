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
                                  const std::string& subject,
                                  const std::string& predicate) {
    for (std::size_t i = 0; i < facts.size(); ++i) {
        if (facts[i].subject == subject && facts[i].predicate == predicate) {
            return &facts[i];
        }
    }
    return nullptr;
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
    const std::string dir = "testdata/stage31";
    std::filesystem::create_directories(dir);

    std::cout << "===== 1. NPC-to-NPC relationship =====\n";
    MemoryBank bank("stage31npc", dir);
    bank.clear();
    expectTrue("npc_relation_update",
               bank.observeTurn("npc:mayor", "谢谢你帮我修好了屋顶。"));
    expectTrue("npc_relation_trust", bank.relation("npc:mayor").trust == 1);
    expectTrue("player_relation_untouched", bank.relation("player").trust == 0);
    expectTrue("npc_reply_relation",
               bank.observeReply("npc:mayor", "我拒绝。"));
    expectTrue("npc_reply_grudge", bank.relation("npc:mayor").grudge == 1);
    const std::string relationPrompt = bank.formatRelations("npc:mayor", 120);
    expectTrue("npc_relation_header",
               contains(relationPrompt, "【你对npc:mayor的关系】"));
    expectTrue("npc_relation_value", contains(relationPrompt, "信任+1"));

    std::cout << "===== 2. Schedule events =====\n";
    expectTrue("schedule_write",
               bank.recordScheduleEvent("去市集买铁", "第2天清晨", "市集", 0.7));
    const std::vector<MemoryBank::Hit> scheduleHits = bank.search("市集", 8);
    expectTrue("schedule_event_type", hasEventType(scheduleHits, "schedule"));
    bool scheduleHasLocation = false;
    for (std::size_t i = 0; i < scheduleHits.size(); ++i) {
        if (scheduleHits[i].eventType == "schedule" &&
            scheduleHits[i].location == "市集" &&
            scheduleHits[i].gameTime == "第2天清晨") {
            scheduleHasLocation = true;
        }
    }
    expectTrue("schedule_metadata", scheduleHasLocation);

    std::cout << "===== 3. NPC-to-NPC dialogue =====\n";
    bank.setCurrentSpeaker("村长");
    MemoryBank::MemoryEvent npcEvent;
    npcEvent.text = "村长: 我在北坡看见墙塌了。";
    npcEvent.speakerId = "村长";
    npcEvent.eventType = "dialogue";
    npcEvent.location = "北坡";
    expectTrue("npc_dialogue_write", bank.appendEvent(npcEvent));
    expectTrue("npc_dialogue_identity",
               bank.appendMemory("村长", "我和铁匠约好了明天修墙。"));
    const std::vector<MemoryBank::Hit> npcHits = bank.search("铁匠 修墙", 8);
    bool npcSpeakerKept = false;
    for (std::size_t i = 0; i < npcHits.size(); ++i) {
        if (npcHits[i].speakerId == "村长" &&
            npcHits[i].text.find("铁匠") != std::string::npos) {
            npcSpeakerKept = true;
            break;
        }
    }
    expectTrue("npc_dialogue_speaker", npcSpeakerKept);
    bank.setCurrentSpeaker("player");

    std::cout << "===== 4. Overheard gossip =====\n";
    expectTrue("overheard_write",
               bank.recordOverheard("村长", "北坡的墙是龙撞塌的", "北坡的墙",
                                    "第2天黄昏", "村口", 0.4));
    const std::vector<MemoryBank::Hit> overheardHits = bank.search("北坡", 8);
    expectTrue("overheard_event_type", hasEventType(overheardHits, "overheard"));
    const std::vector<MemoryFacts::Fact> facts =
        bank.searchFacts("北坡的墙", 8, false);
    const MemoryFacts::Fact* knowledge = findFact(facts, "村长", "knowledge");
    expectTrue("overheard_fact", knowledge != nullptr);
    expectTrue("overheard_source",
               knowledge != nullptr && knowledge->source == "rumor");
    expectTrue("overheard_attribution",
               knowledge != nullptr && contains(knowledge->text, "你听村长说"));
    expectTrue("overheard_prompt",
               contains(bank.formatFacts("北坡", 4, 160), "你听村长说"));

    std::cout << "===== 5. Persistence =====\n";
    expectTrue("flush", bank.flush());
    MemoryBank reloaded("stage31npc", dir);
    expectTrue("reload", reloaded.load());
    expectTrue("reload_npc_relation",
               reloaded.relation("npc:mayor").trust == 1 &&
                   reloaded.relation("npc:mayor").grudge == 1);
    const std::vector<MemoryFacts::Fact> reloadedFacts =
        reloaded.searchFacts("北坡的墙", 8, false);
    const MemoryFacts::Fact* reloadedKnowledge =
        findFact(reloadedFacts, "村长", "knowledge");
    expectTrue("reload_overheard",
               reloadedKnowledge != nullptr &&
                   reloadedKnowledge->source == "rumor");

    if (g_failed != 0) {
        std::cout << "stage31 phase3 memory: FAIL count=" << g_failed << "\n";
        return 1;
    }
    std::cout << "stage31 phase3 memory: PASS\n";
    return 0;
}
