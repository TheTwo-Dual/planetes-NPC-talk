#include "KnowledgeBase.h"
#include "Lorebook.h"
#include "Persona.h"
#include "PromptBuilder.h"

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

std::vector<KnowledgeBase::Hit> sampleHits() {
    std::vector<KnowledgeBase::Hit> hits;
    KnowledgeBase::Hit a;
    a.sentence = "村口铁匠铺还在营业";
    a.source = "village.txt";
    a.score = 8;
    hits.push_back(a);
    return hits;
}

}

int main() {
    writeFile("testdata/persona_blacksmith.txt",
              "name=铁匠老周\n"
              "personality=你是村里的铁匠老周，说话粗声大气，爱谈锤子、铁器和马蹄。资料不够就直说不知道。\n"
              "knowledge=data/fruit.txt\n");
    writeFile("testdata/persona_mayor.txt",
              "name=村长\n"
              "personality=你是这座村子的村长，说话稳重温和，关心村民和节气。资料不够就直说不知道。\n"
              "knowledge=data/weather.txt\n");
    writeFile("testdata/lorebook.txt",
              "魔法=本村西边有一座魔法学院，学徒靠念咒点燃灯火。\n"
              "铁匠铺=铁匠铺在村口，专门给马钉蹄铁。\n");

    Persona blacksmith;
    expectTrue("load_blacksmith",
               blacksmith.loadPersona("testdata/persona_blacksmith.txt"));
    Persona mayor;
    expectTrue("load_mayor", mayor.loadPersona("testdata/persona_mayor.txt"));

    Lorebook lore;
    expectTrue("load_lore", lore.loadFromFile("testdata/lorebook.txt"));

    const std::vector<KnowledgeBase::Hit> hits = sampleHits();
    PromptBuilder builder;

    builder.setPersona(&blacksmith);
    const std::string smithPrompt = builder.buildChatMl("最近生意怎么样？", hits);
    std::cout << "===== blacksmith prompt =====\n" << smithPrompt
              << "===== end blacksmith =====\n";
    expectTrue("smith_has_role",
               smithPrompt.find("铁匠老周") != std::string::npos);
    expectTrue("smith_drops_default_npc",
               smithPrompt.find("智能NPC助手") == std::string::npos);

    builder.setPersona(&mayor);
    const std::string mayorPrompt = builder.buildChatMl("最近生意怎么样？", hits);
    std::cout << "===== mayor prompt =====\n" << mayorPrompt
              << "===== end mayor =====\n";
    expectTrue("mayor_has_role", mayorPrompt.find("村长") != std::string::npos);
    expectTrue("mayor_drops_default_npc",
               mayorPrompt.find("智能NPC助手") == std::string::npos);
    expectTrue("personas_switch",
               smithPrompt.find("铁匠老周") != std::string::npos &&
                   mayorPrompt.find("铁匠老周") == std::string::npos &&
                   mayorPrompt.find("村长") != std::string::npos);

    builder.setPersona(&blacksmith);
    builder.setLorebook(&lore);
    const std::string magicPrompt = builder.buildChatMl("这里的魔法怎么用？", hits);
    std::cout << "===== magic lore prompt =====\n" << magicPrompt
              << "===== end magic lore =====\n";

    const std::size_t posSystem = magicPrompt.find("<|im_start|>system");
    const std::size_t posWorld = magicPrompt.find("【世界设定】");
    const std::size_t posRefs = magicPrompt.find("【参考资料】");
    const std::size_t posSystemEnd = magicPrompt.find("<|im_end|>");

    expectTrue("world_injected", posWorld != std::string::npos);
    expectTrue("world_has_academy",
               magicPrompt.find("魔法学院") != std::string::npos);
    expectTrue("world_in_system",
               posSystem < posWorld && posWorld < posSystemEnd);
    expectTrue("world_before_refs", posWorld < posRefs);
    expectTrue("still_has_kb_hit",
               magicPrompt.find("村口铁匠铺还在营业") != std::string::npos);
    expectTrue("persona_kept_with_lore",
               magicPrompt.find("铁匠老周") != std::string::npos);

    const std::string weatherPrompt = builder.buildChatMl("今天天气很好", hits);
    expectTrue("no_world_without_keyword",
               weatherPrompt.find("【世界设定】") == std::string::npos);
    expectTrue("weather_keeps_persona",
               weatherPrompt.find("铁匠老周") != std::string::npos);

    PromptBuilder baseline;
    const std::string defaultPrompt = baseline.buildChatMl("这里的魔法怎么用？", hits);
    expectTrue("baseline_default_npc",
               defaultPrompt.find("智能NPC助手") != std::string::npos);
    expectTrue("baseline_no_world",
               defaultPrompt.find("【世界设定】") == std::string::npos);

    if (g_failed != 0) {
        std::cout << "stage8 persona+lore: FAIL count=" << g_failed << "\n";
        return 1;
    }
    std::cout << "stage8 persona+lore: PASS\n";
    return 0;
}
