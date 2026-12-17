#include "Persona.h"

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

void writeFile(const std::string& path, const std::string& text) {
    std::ofstream out(path.c_str(), std::ios::trunc);
    out << text;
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

    Persona blacksmith;
    expectTrue("load_blacksmith",
               blacksmith.loadPersona("testdata/persona_blacksmith.txt"));
    expectTrue("blacksmith_name", blacksmith.name() == "铁匠老周");
    expectTrue("blacksmith_knowledge", blacksmith.knowledgePath() == "data/fruit.txt");
    std::cout << "blacksmith prompt=[" << blacksmith.systemPrompt() << "]\n";
    expectTrue("blacksmith_prompt_has_role",
               blacksmith.systemPrompt().find("铁匠老周") != std::string::npos);
    expectTrue("blacksmith_not_default_npc",
               blacksmith.systemPrompt().find("智能NPC助手") == std::string::npos);

    Persona mayor;
    expectTrue("load_mayor", mayor.loadPersona("testdata/persona_mayor.txt"));
    expectTrue("mayor_name", mayor.name() == "村长");
    std::cout << "mayor prompt=[" << mayor.systemPrompt() << "]\n";
    expectTrue("mayor_prompt_has_role",
               mayor.systemPrompt().find("村长") != std::string::npos);
    expectTrue("personas_differ",
               blacksmith.systemPrompt() != mayor.systemPrompt());

    Persona missing;
    expectTrue("missing_file_fails",
               !missing.loadPersona("testdata/persona_does_not_exist.txt"));
    expectTrue("missing_not_loaded", !missing.loaded());

    if (g_failed != 0) {
        std::cout << "stage8 Persona: FAIL count=" << g_failed << "\n";
        return 1;
    }
    std::cout << "stage8 Persona: PASS\n";
    return 0;
}
