#include "MemoryBank.h"
#include "MemoryFacts.h"
#include "Persona.h"
#include "RelationshipBook.h"
#include "SchemaVersions.h"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

namespace {

int g_failed = 0;

void expectTrue(const char* name, bool ok) {
    std::cout << (ok ? "[PASS] " : "[FAIL] ") << name << "\n";
    if (!ok) {
        ++g_failed;
    }
}

void writeFile(const std::string& path, const std::string& content) {
    std::ofstream out(path.c_str(), std::ios::trunc);
    out << content;
}

std::string firstLine(const std::string& path) {
    std::ifstream in(path.c_str());
    std::string line;
    std::getline(in, line);
    return line;
}

std::string dir() {
    return "testdata/stage39";
}

std::string path(const std::string& name) {
    return dir() + "/" + name;
}

}  // namespace

int main() {
    std::filesystem::remove_all(dir());
    std::filesystem::create_directories(dir());

    std::cout << "===== 1. Persona legacy -> header -> reload =====\n";
    writeFile(path("legacy_persona.txt"),
              "name=老周\n"
              "occupation=铁匠\n"
              "personality=沉默寡言，但守信。\n"
              "life_memory=十四岁那年，父亲死在北矿。\n");
    Persona legacyPersona;
    expectTrue("persona_legacy_load", legacyPersona.loadPersona(path("legacy_persona.txt")));
    expectTrue("persona_legacy_name", legacyPersona.name() == "老周");
    expectTrue("persona_save_with_header",
               legacyPersona.save(path("new_persona.txt")));
    expectTrue("persona_header_line",
               firstLine(path("new_persona.txt")) ==
                   edai::schema::header(edai::schema::kPersonaName,
                                        Persona::kSchemaVersion));
    Persona reloadedPersona;
    expectTrue("persona_reload", reloadedPersona.loadPersona(path("new_persona.txt")));
    expectTrue("persona_reload_name", reloadedPersona.name() == "老周");

    writeFile(path("future_persona.txt"),
              "#schema=planetes.persona.v99\n"
              "name=未来人\n"
              "personality=来自未来。\n");
    Persona futurePersona;
    expectTrue("persona_reject_future",
               !futurePersona.loadPersona(path("future_persona.txt")));

    expectTrue("persona_state_save", legacyPersona.saveState(path("legacy.state")));
    expectTrue("persona_state_header",
               firstLine(path("legacy.state")) ==
                   edai::schema::header(edai::schema::kPersonaStateName,
                                        edai::schema::kPersonaState));
    Persona statePersona;
    expectTrue("persona_state_load", statePersona.loadState(path("legacy.state")));
    writeFile(path("future.state"),
              "#schema=planetes.persona_state.v99\n"
              "affection=1\n");
    Persona futureStatePersona;
    expectTrue("persona_state_reject_future",
               !futureStatePersona.loadState(path("future.state")));

    std::cout << "===== 2. Memory bank legacy -> header -> reload =====\n";
    writeFile(path("memory_bank_legacy.txt"), "player: 旧记忆\n");
    MemoryBank legacyBank("legacy", dir());
    expectTrue("memory_legacy_load", legacyBank.load());
    expectTrue("memory_legacy_size", legacyBank.size() == 1);
    expectTrue("memory_legacy_search",
               !legacyBank.search("旧记忆", 1).empty());
    expectTrue("memory_flush", legacyBank.flush());
    expectTrue("memory_header",
               firstLine(path("memory_bank_legacy.txt")) ==
                   edai::schema::header(edai::schema::kMemoryBankName,
                                        MemoryBank::kSchemaVersion));
    expectTrue("memory_layer_header",
               firstLine(path("memory_bank_legacy.hot.txt")) ==
                   edai::schema::header(edai::schema::kMemoryLayerName,
                                        edai::schema::kMemoryLayer));
    MemoryBank reloadedBank("legacy", dir());
    expectTrue("memory_reload", reloadedBank.load());
    expectTrue("memory_reload_size", reloadedBank.size() == 1);
    expectTrue("memory_reload_search",
               !reloadedBank.search("旧记忆", 1).empty());

    writeFile(path("memory_bank_future.txt"),
              "#schema=planetes.memory_bank.v99\n"
              "player: 未来记忆\n");
    MemoryBank futureBank("future", dir());
    expectTrue("memory_reject_future", !futureBank.load());

    std::cout << "===== 3. Legacy layer format -> header =====\n";
    writeFile(path("memory_bank_layer.hot.txt"),
              "0.8|7|face_legacy|npc|旧格式记忆\n");
    MemoryBank layerBank("layer", dir());
    expectTrue("layer_legacy_load", layerBank.load());
    expectTrue("layer_legacy_size", layerBank.hotSize() == 1);
    expectTrue("layer_legacy_search",
               !layerBank.search("旧格式", 1).empty());
    expectTrue("layer_flush", layerBank.flush());
    expectTrue("layer_header",
               firstLine(path("memory_bank_layer.hot.txt")) ==
                   edai::schema::header(edai::schema::kMemoryLayerName,
                                        edai::schema::kMemoryLayer));
    MemoryBank layerReloaded("layer", dir());
    expectTrue("layer_reload", layerReloaded.load());
    expectTrue("layer_reload_size", layerReloaded.hotSize() == 1);

    writeFile(path("memory_bank_futurelayer.hot.txt"),
              "#schema=planetes.memory_layer.v99\n"
              "0.8|7|face_future|npc|未来记忆\n");
    MemoryBank futureLayerBank("futurelayer", dir());
    expectTrue("layer_reject_future", !futureLayerBank.load());

    std::cout << "===== 4. Memory facts legacy -> header =====\n";
    writeFile(path("memory_facts_factsrole.txt"),
              "player|item|碎星剑|witnessed|active|0.90|0.70|1|清晨|铁匠铺|"
              "玩家想看碎星剑。|direct|阿澈|0\n");
    MemoryFacts facts("factsrole", dir());
    expectTrue("facts_legacy_load", facts.load());
    expectTrue("facts_legacy_size", facts.size() == 1);
    expectTrue("facts_flush", facts.flush());
    expectTrue("facts_header",
               firstLine(path("memory_facts_factsrole.txt")) ==
                   edai::schema::header(edai::schema::kMemoryFactsName,
                                        MemoryFacts::kSchemaVersion));
    MemoryFacts reloadedFacts("factsrole", dir());
    expectTrue("facts_reload", reloadedFacts.load());
    expectTrue("facts_reload_size", reloadedFacts.size() == 1);

    writeFile(path("memory_facts_future.txt"),
              "#schema=planetes.memory_facts.v99\n"
              "player|item|未来|witnessed|active|0.90|0.70|1|||未来|||0\n");
    MemoryFacts futureFacts("future", dir());
    expectTrue("facts_reject_future", !futureFacts.load());

    std::cout << "===== 5. Relationship legacy -> header =====\n";
    writeFile(path("relationship_relrole.txt"),
              "player|10|2|0|3|帮忙拉风箱\n");
    RelationshipBook book("relrole", dir());
    expectTrue("relationship_legacy_load", book.load());
    expectTrue("relationship_legacy_size", book.size() == 1);
    expectTrue("relationship_legacy_trust", book.get("player").trust == 10);
    expectTrue("relationship_flush", book.flush());
    expectTrue("relationship_header",
               firstLine(path("relationship_relrole.txt")) ==
                   edai::schema::header(edai::schema::kRelationshipBookName,
                                        RelationshipBook::kSchemaVersion));
    RelationshipBook reloadedBook("relrole", dir());
    expectTrue("relationship_reload", reloadedBook.load());
    expectTrue("relationship_reload_trust", reloadedBook.get("player").trust == 10);

    writeFile(path("relationship_future.txt"),
              "#schema=planetes.relationship.v99\n"
              "player|1|0|0|0|未来\n");
    RelationshipBook futureBook("future", dir());
    expectTrue("relationship_reject_future", !futureBook.load());

    std::cout << "===== 6. Schedule legacy -> header =====\n";
    writeFile(path("schedule_schedrole.txt"),
              "2|0|0.50|清晨|市集|去市集\n");
    MemoryBank scheduleBank("schedrole", dir());
    expectTrue("schedule_legacy_load", scheduleBank.load());
    expectTrue("schedule_legacy_size",
               scheduleBank.scheduleEntries().size() == 1);
    expectTrue("schedule_flush", scheduleBank.flush());
    expectTrue("schedule_header",
               firstLine(path("schedule_schedrole.txt")) ==
                   edai::schema::header(edai::schema::kScheduleName,
                                        edai::schema::kSchedule));
    MemoryBank reloadedSchedule("schedrole", dir());
    expectTrue("schedule_reload", reloadedSchedule.load());
    expectTrue("schedule_reload_size",
               reloadedSchedule.scheduleEntries().size() == 1);

    writeFile(path("schedule_futuresched.txt"),
              "#schema=planetes.schedule.v99\n"
              "2|0|0.50|清晨|市集|未来\n");
    MemoryBank futureSchedule("futuresched", dir());
    expectTrue("schedule_reject_future", !futureSchedule.load());

    std::filesystem::remove_all(dir());
    if (g_failed != 0) {
        std::cout << "stage39 schema migration: FAIL count=" << g_failed << "\n";
        return 1;
    }
    std::cout << "stage39 schema migration: PASS\n";
    return 0;
}
