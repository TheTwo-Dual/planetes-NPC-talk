#include "DialogueMemory.h"
#include "FeatureFlags.h"
#include "GameContext.h"
#include "KnowledgeBase.h"
#include "LlmConfig.h"
#include "Lorebook.h"
#include "MemoryBank.h"
#include "Persona.h"
#include "PromptBuilder.h"
#include "UserProfile.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#ifndef EDAI_SOURCE_DIR
#define EDAI_SOURCE_DIR "."
#endif

namespace {

int g_failed = 0;

struct GoldenCase {
    std::string name;
    std::string prompt;
};

std::string workDir() {
    return std::string(EDAI_SOURCE_DIR) + "/build_golden_work";
}

std::string goldenDir() {
    return std::string(EDAI_SOURCE_DIR) + "/testdata/golden";
}

void writeFile(const std::string& path, const std::string& content) {
    std::ofstream out(path.c_str(), std::ios::trunc);
    out << content;
}

std::string readFile(const std::string& path) {
    std::ifstream in(path.c_str(), std::ios::binary);
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

void expectTrue(const char* name, bool ok) {
    std::cout << (ok ? "[PASS] " : "[FAIL] ") << name << "\n";
    if (!ok) {
        ++g_failed;
    }
}

Persona makePersona() {
    const std::string path = workDir() + "/smith.txt";
    writeFile(path,
              "name=老周\n"
              "age=47\n"
              "gender=男\n"
              "occupation=铁匠\n"
              "personality=沉默寡言，但守信。\n"
              "speechStyle=短句，带铁匠比喻。\n"
              "catchphrase=火候不到，急不得。\n"
              "background=在村口开了三十年铁匠铺。\n"
              "goal=把碎星剑的断刃重新接上。\n"
              "fear=炉火熄灭。\n"
              "tabooTopics=北矿\n"
              "relationships=和村长认识多年\n"
              "life_memory=十四岁那年，父亲死在北矿。\n"
              "life_memory=灰精灵商人用假银币骗过我。\n"
              "intellect=熟悉金属和炉火。\n"
              "knowledgeScope=只关心村子和铁匠铺。\n"
              "attitude=对陌生人先观察。\n"
              "appearanceID=smith\n"
              "initialAffection=50\n"
              "initialMood=平静\n"
              "talkWillingness=100\n");
    Persona persona;
    persona.loadPersona(path);
    return persona;
}

std::unique_ptr<MemoryBank> makeMemory(const std::string& name) {
    const std::string dir = workDir() + "/memory";
    std::filesystem::create_directories(dir);
    std::unique_ptr<MemoryBank> bank(new MemoryBank(name, dir));
    bank->clear();
    bank->appendMemory("user", "我想看看那把碎星剑。", "平静");
    bank->appendMemory("assistant", "断刃还没接好，别碰。", "警惕");

    MemoryFacts::Fact fact;
    fact.subject = "player";
    fact.predicate = "item";
    fact.object = "碎星剑";
    fact.text = "玩家想看碎星剑。";
    fact.status = "active";
    fact.source = "witnessed";
    fact.confidence = 0.9;
    fact.importance = 0.7;
    fact.turn = 1;
    fact.gameTime = "清晨";
    fact.location = "铁匠铺";
    bank->addFact(fact);
    bank->recordRelationshipEvent("player", "help", "帮忙拉风箱", 0.6);
    return bank;
}

DialogueMemory makeHistory() {
    DialogueMemory memory(1, MemoryMode::WINDOW_WITH_SUMMARY);
    memory.addUser("早上好。");
    memory.addAssistant("{\"action\":\"点头\",\"dialogue\":\"早。炉子刚生上。\",\"emotion\":\"平静\"}",
                        "早。炉子刚生上。");
    memory.addUser("碎星剑修好了吗？");
    memory.addAssistant("{\"action\":\"擦汗\",\"dialogue\":\"还差最后一道火。\",\"emotion\":\"疲惫\"}",
                        "还差最后一道火。");
    return memory;
}

std::vector<KnowledgeBase::Hit> makeHits() {
    std::vector<KnowledgeBase::Hit> hits;
    KnowledgeBase::Hit first;
    first.sentence = "碎星剑的断刃要用陨铁重新接合。";
    first.source = "village_smith.txt";
    first.score = 12;
    first.layerLabel = "world";
    hits.push_back(first);
    KnowledgeBase::Hit second;
    second.sentence = "北矿在十年前的塌方后封闭了。";
    second.source = "village_history.txt";
    second.score = 7;
    second.layerLabel = "world";
    hits.push_back(second);
    return hits;
}

Lorebook makeLorebook() {
    Lorebook lore;
    lore.addEntry("碎星剑", "碎星剑由陨铁打造，刃上有星纹。");
    lore.addEntry("铁匠铺", "铁匠铺在村口，炉火常年不熄。");
    return lore;
}

GameContext makeScene() {
    GameContext scene;
    scene.gameTime = "清晨";
    scene.npcLocation = "铁匠铺";
    scene.npcState = "正在打铁";
    scene.weather = "小雨";
    scene.playerState = "疲惫";
    scene.lastEvent = "玩家推门进来";
    return scene;
}

std::string buildFullPrompt() {
    Persona persona = makePersona();
    std::unique_ptr<MemoryBank> bank = makeMemory("golden_full");
    DialogueMemory history = makeHistory();
    Lorebook lore = makeLorebook();
    const std::vector<KnowledgeBase::Hit> hits = makeHits();
    UserProfile profile;
    profile.setDisplayName("阿澈");
    profile.recordInteraction();

    LlmConfig config;
    config.nCtx = 2048;
    config.nPredict = 256;
    PromptBuilder builder(config);
    FeatureFlags flags;
    builder.setFlags(flags);
    builder.setPersona(&persona);
    builder.setLorebook(&lore);
    builder.setMemoryBank(bank.get());
    builder.setGameContext(makeScene());
    Entity partner;
    partner.id = "player";
    partner.name = "阿澈";
    partner.appearanceID = "player_default";
    builder.setDialoguePartner(partner);
    return builder.buildChatMl("碎星剑真的能修好吗？", hits, &profile, &history,
                               "好奇", &persona, &lore, std::string(),
                               "【任务】玩家把断刃交给了老周。");
}

std::string buildChitchatPrompt() {
    Persona persona = makePersona();
    std::unique_ptr<MemoryBank> bank = makeMemory("golden_chitchat");
    Lorebook lore = makeLorebook();
    UserProfile profile;
    profile.setDisplayName("阿澈");
    profile.recordInteraction();

    LlmConfig config;
    config.nCtx = 2048;
    config.nPredict = 256;
    PromptBuilder builder(config);
    FeatureFlags flags;
    builder.setFlags(flags);
    builder.setPersona(&persona);
    builder.setLorebook(&lore);
    builder.setMemoryBank(bank.get());
    builder.setGameContext(makeScene());
    Entity partner;
    partner.id = "player";
    partner.name = "阿澈";
    builder.setDialoguePartner(partner);
    return builder.buildChatMl("嗯。", {}, &profile, nullptr, "平静", &persona,
                               &lore);
}

std::string buildEmotePrompt() {
    Persona persona = makePersona();
    std::unique_ptr<MemoryBank> bank = makeMemory("golden_emote");
    DialogueMemory history = makeHistory();

    LlmConfig config;
    config.nCtx = 2048;
    config.nPredict = 256;
    PromptBuilder builder(config);
    FeatureFlags flags;
    flags.enableJsonOutput = false;
    flags.enableEmote = true;
    flags.enableBrevityHint = true;
    builder.setFlags(flags);
    builder.setPersona(&persona);
    builder.setMemoryBank(bank.get());
    builder.setGameContext(makeScene());
    return builder.buildChatMl("再说说碎星剑。", {}, nullptr, &history, "平静",
                               &persona, nullptr);
}

std::string buildNoHistoryJsonPrompt() {
    Persona persona = makePersona();
    std::unique_ptr<MemoryBank> bank = makeMemory("golden_no_history");

    LlmConfig config;
    config.nCtx = 2048;
    config.nPredict = 256;
    PromptBuilder builder(config);
    FeatureFlags flags;
    builder.setFlags(flags);
    builder.setPersona(&persona);
    builder.setMemoryBank(bank.get());
    return builder.buildChatMl("你好。", {}, nullptr, nullptr, "平静", &persona,
                               nullptr);
}

std::string buildEmptyPersonaPrompt() {
    LlmConfig config;
    config.nCtx = 2048;
    config.nPredict = 256;
    config.systemPrompt.clear();
    PromptBuilder builder(config);
    FeatureFlags flags;
    builder.setFlags(flags);
    return builder.buildChatMl("你好。", {});
}

std::string buildHardCapPrompt() {
    Persona persona = makePersona();
    std::unique_ptr<MemoryBank> bank = makeMemory("golden_hard_cap");
    DialogueMemory history = makeHistory();
    Lorebook lore = makeLorebook();
    std::vector<KnowledgeBase::Hit> hits;
    for (int i = 0; i < 3; ++i) {
        KnowledgeBase::Hit hit;
        for (int j = 0; j < 700; ++j) {
            hit.sentence += "你";
        }
        hit.source = "long_" + std::to_string(i) + ".txt";
        hit.score = 10 - i;
        hits.push_back(hit);
    }
    std::string longInput;
    for (int i = 0; i < 500; ++i) {
        longInput += "你";
    }

    LlmConfig config;
    config.nCtx = 1024;
    config.nPredict = 256;
    PromptBuilder builder(config);
    FeatureFlags flags;
    builder.setFlags(flags);
    builder.setPersona(&persona);
    builder.setLorebook(&lore);
    builder.setMemoryBank(bank.get());
    builder.setGameContext(makeScene());
    return builder.buildChatMl(longInput, hits, nullptr, &history, "疲惫",
                               &persona, &lore);
}

std::string firstDifference(const std::string& expected,
                            const std::string& actual) {
    const std::size_t limit = std::min(expected.size(), actual.size());
    for (std::size_t i = 0; i < limit; ++i) {
        if (expected[i] != actual[i]) {
            std::ostringstream out;
            out << "at byte " << i << " expected="
                << static_cast<int>(static_cast<unsigned char>(expected[i]))
                << " actual="
                << static_cast<int>(static_cast<unsigned char>(actual[i]));
            return out.str();
        }
    }
    if (expected.size() != actual.size()) {
        return "length expected=" + std::to_string(expected.size()) +
               " actual=" + std::to_string(actual.size());
    }
    return "identical";
}

}  // namespace

int main(int argc, char** argv) {
    const bool update = argc > 1 && std::string(argv[1]) == "--update";
    std::filesystem::remove_all(workDir());
    std::filesystem::create_directories(workDir());
    if (update) {
        std::filesystem::create_directories(goldenDir());
    }

    std::vector<GoldenCase> cases;
    cases.push_back({"full", buildFullPrompt()});
    cases.push_back({"chitchat", buildChitchatPrompt()});
    cases.push_back({"emote", buildEmotePrompt()});
    cases.push_back({"no_history_json", buildNoHistoryJsonPrompt()});
    cases.push_back({"empty_persona", buildEmptyPersonaPrompt()});
    cases.push_back({"hard_cap", buildHardCapPrompt()});

    for (std::size_t i = 0; i < cases.size(); ++i) {
        const std::string path = goldenDir() + "/" + cases[i].name + ".prompt.txt";
        if (update) {
            writeFile(path, cases[i].prompt);
            expectTrue((cases[i].name + "_written").c_str(), true);
            continue;
        }
        const std::string expected = readFile(path);
        if (expected.empty()) {
            expectTrue((cases[i].name + "_golden_missing").c_str(), false);
            continue;
        }
        const bool same = expected == cases[i].prompt;
        expectTrue((cases[i].name + "_golden").c_str(), same);
        if (!same) {
            std::cout << "  " << firstDifference(expected, cases[i].prompt) << "\n";
        }
    }

    std::filesystem::remove_all(workDir());
    if (g_failed != 0) {
        std::cout << "stage38 golden prompt: FAIL count=" << g_failed << "\n";
        return 1;
    }
    std::cout << "stage38 golden prompt: PASS\n";
    return 0;
}
