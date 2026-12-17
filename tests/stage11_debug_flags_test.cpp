#include "DebugCommands.h"
#include "FeatureFlags.h"
#include "IntelligentCache.h"
#include "KnowledgeBase.h"
#include "Lorebook.h"
#include "MemoryBank.h"
#include "MockLlmEngine.h"
#include "Persona.h"
#include "PromptBuilder.h"
#include "ResponseGenerator.h"

#include <chrono>
#include <cstdlib>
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
    writeFile("testdata/personas/mayor.txt",
              "name=村长\n"
              "personality=你是这座村子的村长，说话稳重温和。\n"
              "knowledge=data/weather.txt\n"
              "affection=50\n"
              "state=空闲\n");
    writeFile("testdata/personas/blacksmith.txt",
              "name=铁匠老周\n"
              "personality=你是村里的铁匠老周。\n"
              "knowledge=data/fruit.txt\n");
    writeFile("testdata/lorebook_stage11.txt",
              "魔法=本村西边有一座魔法学院，学徒靠念咒点燃灯火。\n"
              "铁匠铺=铁匠铺在村口，专门给马钉蹄铁。\n");

    Persona persona;
    std::string personaPath = "testdata/personas/mayor.txt";
    bool personaLoaded = persona.loadPersona(personaPath);
    expectTrue("load_mayor", personaLoaded);

    Lorebook lorebook;
    expectTrue("load_lore", lorebook.loadFromFile("testdata/lorebook_stage11.txt"));

    MemoryBank memoryBank("mayor", "testdata");
    memoryBank.clear();
    expectTrue("seed_memory",
               memoryBank.appendMemory("mayor", "玩家给铁剑起名叫碎星"));
    std::string memoryRole = "mayor";

    IntelligentCache cache(16, "testdata/stage11_cache.dat");
    cache.clear();

    FeatureFlags flags;
    PromptBuilder builder;
    builder.setPersona(&persona);
    builder.setLorebook(&lorebook);
    builder.setFlags(flags);

    MockLlmEngine mock;
    mock.setStreamDelay(std::chrono::milliseconds(0));
    ResponseGenerator generator(7, &mock, builder);
    generator.setFlags(flags);
    generator.setCache(&cache);
    generator.setMemoryBank(&memoryBank);

    DebugContext ctx;
    ctx.persona = &persona;
    ctx.personaPath = &personaPath;
    ctx.personaLoaded = &personaLoaded;
    ctx.personaDir = "testdata/personas";
    ctx.lorebook = &lorebook;
    ctx.memoryBank = &memoryBank;
    ctx.memoryRole = &memoryRole;
    ctx.cache = &cache;
    ctx.promptBuilder = &builder;
    ctx.generator = &generator;
    ctx.flags = &flags;
    DebugCommands debug(ctx);

    expectTrue("slash_is_command", DebugCommands::isCommand("/persona list"));
    expectTrue("plain_not_command", !DebugCommands::isCommand("今天天气怎么样"));

    const std::string listed = debug.execute("/persona list");
    std::cout << "persona list=\n" << listed << "\n";
    expectTrue("list_has_mayor", listed.find("mayor") != std::string::npos);
    expectTrue("list_has_blacksmith", listed.find("blacksmith") != std::string::npos);

    const std::string created =
        debug.execute("/persona create test_npc \"爱笑的铁匠\"");
    std::cout << "create=[" << created << "]\n";
    expectTrue("create_ok", created.find("已创建角色: test_npc") != std::string::npos);

    const std::string listedAfter = debug.execute("/persona list");
    std::cout << "persona list after create=\n" << listedAfter << "\n";
    expectTrue("list_has_test_npc", listedAfter.find("test_npc") != std::string::npos);

    Persona createdFile;
    expectTrue("created_file_loads",
               createdFile.loadPersona("testdata/personas/test_npc.txt"));
    expectTrue("created_personality",
               createdFile.personality().find("爱笑的铁匠") != std::string::npos);

    const std::string searched = debug.execute("/memory search 碎星");
    std::cout << "memory search=\n" << searched << "\n";
    expectTrue("search_hits_star",
               searched.find("碎星") != std::string::npos &&
                   searched.find("hits=0") == std::string::npos);

    const std::string stateBefore = debug.execute("/state");
    std::cout << "state before=[" << stateBefore << "]\n";
    expectTrue("state_default_50", stateBefore.find("好感度=50") != std::string::npos);

    const std::string setAff = debug.execute("/state set affection 80");
    std::cout << "set affection=[" << setAff << "]\n";
    expectTrue("set_affection_ok", setAff.find("已设置好感度=80") != std::string::npos);
    expectTrue("persona_affection_80", persona.affection() == 80);

    const std::string prompt80 =
        builder.buildChatMl("给我一把铁剑", sampleHits());
    std::cout << "===== prompt affection 80 =====\n" << prompt80
              << "===== end =====\n";
    expectTrue("prompt_has_affection_80",
               prompt80.find("当前好感度：80") != std::string::npos);

    const std::string happy = "太棒了，我今天很开心";
    FeatureFlags withSentiment;
    withSentiment.enableSentiment = true;
    withSentiment.enableLorebook = true;
    builder.setFlags(withSentiment);
    const std::string promptEmotion =
        builder.buildChatMl(happy, sampleHits(), nullptr, nullptr, "愉悦");
    expectTrue("sentiment_on_has_emotion",
               promptEmotion.find("当前对话对象现在似乎感到愉悦") != std::string::npos);

    FeatureFlags noSentiment = withSentiment;
    noSentiment.enableSentiment = false;
    builder.setFlags(noSentiment);
    const std::string promptNoEmotion =
        builder.buildChatMl(happy, sampleHits(), nullptr, nullptr, "愉悦");
    std::cout << "===== prompt sentiment off =====\n" << promptNoEmotion
              << "===== end =====\n";
    expectTrue("sentiment_off_no_emotion",
               promptNoEmotion.find("当前对话对象现在似乎感到") == std::string::npos &&
                   promptNoEmotion.find("愉悦") == std::string::npos);

    FeatureFlags withLore;
    withLore.enableLorebook = true;
    builder.setFlags(withLore);
    const std::string promptLore =
        builder.buildChatMl("这里的魔法怎么用？", sampleHits());
    expectTrue("lore_on_has_world",
               promptLore.find("【世界设定】") != std::string::npos &&
                   promptLore.find("魔法学院") != std::string::npos);

    FeatureFlags noLore = withLore;
    noLore.enableLorebook = false;
    builder.setFlags(noLore);
    const std::string promptNoLore =
        builder.buildChatMl("这里的魔法怎么用？", sampleHits());
    std::cout << "===== prompt lore off =====\n" << promptNoLore
              << "===== end =====\n";
    expectTrue("lore_off_no_world",
               promptNoLore.find("【世界设定】") == std::string::npos &&
                   promptNoLore.find("魔法学院") == std::string::npos);

    ::setenv("EDAI_DISABLE_SENTIMENT", "1", 1);
    ::setenv("EDAI_DISABLE_LOREBOOK", "1", 1);
    const FeatureFlags fromEnv = FeatureFlags::fromEnv();
    std::cout << "flags from env=[" << fromEnv.describe() << "]\n";
    expectTrue("env_disables_sentiment", !fromEnv.enableSentiment);
    expectTrue("env_disables_lorebook", !fromEnv.enableLorebook);
    expectTrue("env_keeps_cache", fromEnv.enableCache);
    ::unsetenv("EDAI_DISABLE_SENTIMENT");
    ::unsetenv("EDAI_DISABLE_LOREBOOK");

    const std::string help = debug.execute("/help");
    expectTrue("help_has_persona", help.find("/persona list") != std::string::npos);
    expectTrue("help_has_state", help.find("/state set affection") != std::string::npos);

    const std::string deleted = debug.execute("/persona delete test_npc");
    std::cout << "delete=[" << deleted << "]\n";
    expectTrue("delete_ok", deleted.find("已删除角色: test_npc") != std::string::npos);

    if (g_failed != 0) {
        std::cout << "stage11 debug flags: FAIL count=" << g_failed << "\n";
        return 1;
    }
    std::cout << "stage11 debug flags: PASS\n";
    return 0;
}
