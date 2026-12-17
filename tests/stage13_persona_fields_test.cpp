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

bool hasEmptyLabeledLine(const std::string& text, const std::string& label) {
    const std::string needle = label + "：\n";
    const std::string needlePeriod = label + "：。";
    const std::string needleEq = label + "=";
    return text.find(needle) != std::string::npos ||
           text.find(needlePeriod) != std::string::npos ||
           text.find(needleEq) != std::string::npos;
}

std::vector<KnowledgeBase::Hit> sampleHits() {
    std::vector<KnowledgeBase::Hit> hits;
    KnowledgeBase::Hit a;
    a.sentence = "村里果园以苹果闻名";
    a.source = "world.txt";
    a.score = 4;
    a.layerLabel = "世界常识";
    hits.push_back(a);
    return hits;
}

}

int main() {
    std::filesystem::create_directories("testdata/personas");
    writeFile("testdata/personas/mayor.txt",
              "name=村长\n"
              "age=60\n"
              "gender=男\n"
              "occupation=村长\n"
              "personality=说话稳重温厚，关心村民和节气\n"
              "speechStyle=语速慢，喜欢用“孩子啊”作为开头\n"
              "catchphrase=孩子啊，听我说\n"
              "background=年轻时曾在魔法学院当过杂役，对魔法略知一二，但不愿多谈\n"
              "goal=希望村子平安度过这个冬天\n"
              "fear=村子被战火波及\n"
              "tabooTopics=魔法学院，战争\n"
              "relationships=铁匠老周是多年老友；对镇上的商人不太信任\n"
              "initialAffection=50\n"
              "initialMood=平静\n"
              "knowledge=data\n"
              "knowledge_dir=testdata/knowledge/personas/mayor\n");
    writeFile("testdata/personas/sparse.txt",
              "name=路人甲\n"
              "personality=你是路过的村民。\n");

    Persona mayor;
    expectTrue("load_mayor", mayor.loadPersona("testdata/personas/mayor.txt"));
    expectTrue("mayor_name", mayor.name() == "村长");
    expectTrue("mayor_age", mayor.getAge() == "60");
    expectTrue("mayor_gender", mayor.getGender() == "男");
    expectTrue("mayor_occupation", mayor.getOccupation() == "村长");
    expectTrue("mayor_speech",
               mayor.getSpeechStyle().find("语速慢") != std::string::npos);
    expectTrue("mayor_catchphrase", mayor.getCatchphrase() == "孩子啊，听我说");
    expectTrue("mayor_background",
               mayor.getBackground().find("魔法学院") != std::string::npos);
    expectTrue("mayor_goal", mayor.getGoal().find("冬天") != std::string::npos);
    expectTrue("mayor_fear", mayor.getFear().find("战火") != std::string::npos);
    expectTrue("mayor_taboo",
               mayor.getTabooTopics().find("魔法学院") != std::string::npos);
    expectTrue("mayor_relations",
               mayor.getRelationships().find("铁匠老周") != std::string::npos);
    expectTrue("mayor_mood", mayor.getMood() == "平静");
    expectTrue("mayor_affection", mayor.affection() == 50);
    expectTrue("mayor_initial_affection", mayor.initialAffection() == 50);

    PromptBuilder builder;
    builder.setPersona(&mayor);
    const std::string prompt = builder.buildChatMl("今年冬天怎么办？", sampleHits());
    std::cout << "===== mayor system prompt =====\n" << prompt
              << "===== end =====\n";

    expectTrue("prompt_has_name_age_job",
               prompt.find("姓名：村长") != std::string::npos &&
                   prompt.find("年龄：60") != std::string::npos &&
                   prompt.find("职业：村长") != std::string::npos);
    expectTrue("prompt_has_personality",
               prompt.find("说话稳重温厚") != std::string::npos);
    expectTrue("prompt_has_speechStyle",
               prompt.find("说话风格：语速慢") != std::string::npos);
    expectTrue("prompt_has_catchphrase",
               prompt.find("口头禅：孩子啊，听我说") != std::string::npos);
    expectTrue("prompt_has_background",
               prompt.find("背景：年轻时曾在魔法学院当过杂役") != std::string::npos);
    expectTrue("prompt_has_goal",
               prompt.find("目标：希望村子平安度过这个冬天") != std::string::npos);
    expectTrue("prompt_has_fear",
               prompt.find("顾虑：村子被战火波及") != std::string::npos);
    expectTrue("prompt_has_relations",
               prompt.find("关系：铁匠老周是多年老友") != std::string::npos);
    expectTrue("prompt_has_taboo",
               prompt.find("以下话题你不愿意主动提起：魔法学院，战争") !=
                   std::string::npos);
    expectTrue("prompt_has_state",
               prompt.find("当前好感度：50") != std::string::npos &&
                   prompt.find("情绪：平静") != std::string::npos);

    Persona sparse;
    expectTrue("load_sparse", sparse.loadPersona("testdata/personas/sparse.txt"));
    expectTrue("sparse_empty_speech", sparse.getSpeechStyle().empty());
    expectTrue("sparse_empty_taboo", sparse.getTabooTopics().empty());
    expectTrue("sparse_empty_relations", sparse.getRelationships().empty());
    builder.setPersona(&sparse);
    const std::string sparsePrompt =
        builder.buildChatMl("你好", sampleHits());
    std::cout << "===== sparse prompt =====\n" << sparsePrompt
              << "===== end =====\n";
    expectTrue("sparse_skips_speech",
               sparsePrompt.find("说话风格：") == std::string::npos);
    expectTrue("sparse_skips_catchphrase",
               sparsePrompt.find("口头禅：") == std::string::npos);
    expectTrue("sparse_skips_background",
               sparsePrompt.find("背景：") == std::string::npos);
    expectTrue("sparse_skips_goal", sparsePrompt.find("目标：") == std::string::npos);
    expectTrue("sparse_skips_fear", sparsePrompt.find("顾虑：") == std::string::npos);
    expectTrue("sparse_skips_taboo",
               sparsePrompt.find("以下话题你不愿意主动提起：") == std::string::npos);
    expectTrue("sparse_skips_relations",
               sparsePrompt.find("关系：") == std::string::npos);
    expectTrue("sparse_no_empty_eq",
               !hasEmptyLabeledLine(sparsePrompt, "speechStyle") &&
                   sparsePrompt.find("speechStyle=") == std::string::npos &&
                   sparsePrompt.find("tabooTopics=") == std::string::npos &&
                   sparsePrompt.find("catchphrase=") == std::string::npos);

    std::string personaPath = "testdata/personas/mayor.txt";
    bool personaLoaded = true;
    builder.setPersona(&mayor);
    DebugContext ctx;
    ctx.persona = &mayor;
    ctx.personaPath = &personaPath;
    ctx.personaLoaded = &personaLoaded;
    ctx.personaDir = "testdata/personas";
    ctx.promptBuilder = &builder;
    DebugCommands debug(ctx);

    const std::string shown = debug.execute("/persona show mayor");
    std::cout << "===== /persona show mayor =====\n" << shown
              << "===== end =====\n";
    expectTrue("show_has_speech",
               shown.find("speechStyle=") != std::string::npos &&
                   shown.find("语速慢") != std::string::npos);
    expectTrue("show_has_taboo", shown.find("tabooTopics=") != std::string::npos);

    const std::string edited =
        debug.execute("/persona edit mayor speechStyle \"严肃冷硬\"");
    std::cout << "edit=[" << edited << "]\n";
    expectTrue("edit_ok", edited.find("已修改") != std::string::npos);
    expectTrue("edit_in_memory", mayor.getSpeechStyle() == "严肃冷硬");

    const std::string promptAfter =
        builder.buildChatMl("今年冬天怎么办？", sampleHits());
    std::cout << "===== prompt after edit =====\n" << promptAfter
              << "===== end =====\n";
    expectTrue("prompt_updated_speech",
               promptAfter.find("说话风格：严肃冷硬") != std::string::npos);
    expectTrue("prompt_drops_old_speech",
               promptAfter.find("语速慢") == std::string::npos);

    Persona reloaded;
    expectTrue("reload_after_edit",
               reloaded.loadPersona("testdata/personas/mayor.txt"));
    expectTrue("saved_speech", reloaded.getSpeechStyle() == "严肃冷硬");

    if (g_failed != 0) {
        std::cout << "stage13 persona fields: FAIL count=" << g_failed << "\n";
        return 1;
    }
    std::cout << "stage13 persona fields: PASS\n";
    return 0;
}
