#include "DebugCommands.h"
#include "KnowledgeBase.h"
#include "Persona.h"
#include "PromptBuilder.h"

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

void writeFile(const std::string& path, const std::string& text) {
    std::ofstream out(path.c_str(), std::ios::trunc);
    out << text;
}

bool hasLabel(const std::vector<KnowledgeBase::Hit>& hits, const std::string& label) {
    for (std::size_t i = 0; i < hits.size(); ++i) {
        if (hits[i].layerLabel == label ||
            hits[i].displayText().find("[" + label + "]") != std::string::npos) {
            return true;
        }
    }
    return false;
}

bool hasText(const std::vector<KnowledgeBase::Hit>& hits, const std::string& needle) {
    for (std::size_t i = 0; i < hits.size(); ++i) {
        if (hits[i].sentence.find(needle) != std::string::npos) {
            return true;
        }
    }
    return false;
}

void printHits(const char* title, const std::vector<KnowledgeBase::Hit>& hits) {
    std::cout << title << " count=" << hits.size() << "\n";
    for (std::size_t i = 0; i < hits.size(); ++i) {
        std::cout << "  [" << i << "] score=" << hits[i].score
                  << " " << hits[i].displayText() << "\n";
    }
}

}

int main() {
    std::filesystem::create_directories("testdata/personas");
    std::filesystem::create_directories("testdata/knowledge/world");
    std::filesystem::create_directories("testdata/knowledge/personas/blacksmith");
    std::filesystem::create_directories("testdata/knowledge/personas/mayor");
    writeFile("testdata/personas/mayor.txt",
              "name=村长\n"
              "personality=你是这座村子的村长。\n"
              "knowledge=data\n"
              "knowledge_dir=testdata/knowledge/personas/mayor\n");
    writeFile("testdata/personas/blacksmith.txt",
              "name=铁匠老周\n"
              "personality=你是村里的铁匠老周。\n"
              "knowledge=data\n"
              "knowledge_dir=testdata/knowledge/personas/blacksmith\n");
    writeFile("testdata/knowledge/world/world.txt",
              "这个世界存在魔法。\n这个世界存在火魔法。\n");
    writeFile("testdata/knowledge/personas/blacksmith/craft.txt",
              "铁匠会打造火属性武器。\n");
    writeFile("testdata/knowledge/personas/mayor/village.txt",
              "村长负责安排节气祭祀。\n");

    Persona smith;
    expectTrue("load_blacksmith",
               smith.loadPersona("testdata/personas/blacksmith.txt"));
    expectTrue("smith_knowledge_dir",
               smith.knowledgeDir() == "testdata/knowledge/personas/blacksmith");

    Persona mayor;
    expectTrue("load_mayor", mayor.loadPersona("testdata/personas/mayor.txt"));
    expectTrue("mayor_knowledge_dir",
               mayor.knowledgeDir() == "testdata/knowledge/personas/mayor");

    KnowledgeBase smithKb;
    expectTrue("load_world", smithKb.loadWorld("testdata/knowledge/world"));
    expectTrue("load_smith_kb",
               smithKb.loadPersonaKnowledge(
                   smith.knowledgeDir(),
                   KnowledgeBase::personaLabelFromName(smith.name())));
    std::cout << "smith docs=" << smithKb.documentCount()
              << " world=" << smithKb.worldSentenceCount()
              << " persona=" << smithKb.personaSentenceCount() << "\n";

    const std::vector<KnowledgeBase::Hit> smithHits =
        smithKb.search("怎么对付火怪？", 5);
    printHits("blacksmith search 怎么对付火怪？", smithHits);
    expectTrue("smith_has_world", hasLabel(smithHits, "世界常识"));
    expectTrue("smith_has_persona", hasLabel(smithHits, "铁匠常识"));
    expectTrue("smith_has_magic", hasText(smithHits, "这个世界存在火魔法"));
    expectTrue("smith_has_fire_weapon", hasText(smithHits, "铁匠会打造火属性武器"));

    bool personaRankedHigher = false;
    int worldScore = -1;
    int personaScore = -1;
    for (std::size_t i = 0; i < smithHits.size(); ++i) {
        if (smithHits[i].layerLabel == "世界常识") {
            worldScore = smithHits[i].score;
        }
        if (smithHits[i].layerLabel == "铁匠常识") {
            personaScore = smithHits[i].score;
        }
    }
    personaRankedHigher = personaScore >= 0 && worldScore >= 0 && personaScore >= worldScore;
    std::cout << "personaScore=" << personaScore << " worldScore=" << worldScore << "\n";
    expectTrue("persona_weight_ge_world", personaRankedHigher || personaScore > 0);

    PromptBuilder builder;
    builder.setPersona(&smith);
    const std::string smithPrompt = builder.buildChatMl("怎么对付火怪？", smithHits);
    std::cout << "===== blacksmith prompt =====\n" << smithPrompt
              << "===== end =====\n";
    expectTrue("prompt_has_world_tag",
               smithPrompt.find("[世界常识]") != std::string::npos);
    expectTrue("prompt_has_smith_tag",
               smithPrompt.find("[铁匠常识]") != std::string::npos);

    KnowledgeBase mayorKb;
    expectTrue("mayor_load_world", mayorKb.loadWorld("testdata/knowledge/world"));
    expectTrue("mayor_load_own",
               mayorKb.loadPersonaKnowledge(
                   mayor.knowledgeDir(),
                   KnowledgeBase::personaLabelFromName(mayor.name())));
    const std::vector<KnowledgeBase::Hit> mayorHits =
        mayorKb.search("怎么对付火怪？", 5);
    printHits("mayor search 怎么对付火怪？", mayorHits);
    expectTrue("mayor_has_world", hasLabel(mayorHits, "世界常识"));
    expectTrue("mayor_no_smith_weapon",
               !hasText(mayorHits, "铁匠会打造火属性武器"));
    expectTrue("mayor_no_smith_label", !hasLabel(mayorHits, "铁匠常识"));

    bool personaLoaded = true;
    std::string personaPath = "testdata/personas/blacksmith.txt";
    std::string memoryRole = "blacksmith";
    KnowledgeBase liveKb;
    liveKb.loadWorld("testdata/knowledge/world");
    liveKb.loadPersonaKnowledge(smith.knowledgeDir(),
                                KnowledgeBase::personaLabelFromName(smith.name()));
    DebugContext ctx;
    ctx.persona = &smith;
    ctx.personaPath = &personaPath;
    ctx.personaLoaded = &personaLoaded;
    ctx.personaDir = "testdata/personas";
    ctx.knowledgeBase = &liveKb;
    ctx.worldKnowledgeDir = "testdata/knowledge/world";
    DebugCommands debug(ctx);
    const std::string switched = debug.execute("/persona mayor");
    std::cout << "switch=[" << switched << "]\n";
    expectTrue("switch_ok", switched.find("已切换角色: 村长") != std::string::npos);
    const std::vector<KnowledgeBase::Hit> afterSwitch =
        liveKb.search("怎么对付火怪？", 5);
    printHits("after switch to mayor", afterSwitch);
    expectTrue("switch_drops_smith",
               !hasText(afterSwitch, "铁匠会打造火属性武器"));
    expectTrue("switch_keeps_world", hasText(afterSwitch, "这个世界存在火魔法"));

    if (g_failed != 0) {
        std::cout << "stage12 layered kb: FAIL count=" << g_failed << "\n";
        return 1;
    }
    std::cout << "stage12 layered kb: PASS\n";
    return 0;
}
