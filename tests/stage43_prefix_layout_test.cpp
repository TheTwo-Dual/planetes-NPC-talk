#include "FeatureFlags.h"
#include "GameContext.h"
#include "LlmConfig.h"
#include "Persona.h"
#include "PromptBuilder.h"

#include <iostream>
#include <string>

#ifndef EDAI_SOURCE_DIR
#define EDAI_SOURCE_DIR "."
#endif

namespace {

int g_failed = 0;

void expectTrue(const char* name, bool ok) {
    std::cout << (ok ? "[PASS] " : "[FAIL] ") << name << "\n";
    if (!ok) {
        ++g_failed;
    }
}

std::size_t commonPrefixChars(const std::string& a, const std::string& b) {
    const std::size_t limit = a.size() < b.size() ? a.size() : b.size();
    std::size_t i = 0;
    while (i < limit && a[i] == b[i]) {
        ++i;
    }
    return i;
}

}  // namespace

int main() {
    const std::string personaPath =
        std::string(EDAI_SOURCE_DIR) + "/testdata/scenarios/smith.txt";
    Persona persona;
    if (!persona.loadPersona(personaPath)) {
        std::cerr << "cannot load persona: " << personaPath << "\n";
        return 1;
    }

    LlmConfig config;
    config.nCtx = 2048;
    config.nPredict = 128;
    PromptBuilder builder(config);
    FeatureFlags flags;
    builder.setFlags(flags);
    builder.setPersona(&persona);

    Entity partner;
    partner.id = "player";
    partner.name = "阿澈";
    builder.setDialoguePartner(partner);

    GameContext scene;
    scene.gameTime = "清晨";
    scene.npcLocation = "铁匠铺";
    scene.npcState = "打铁中";
    builder.setGameContext(scene);

    persona.setAffection(50);
    persona.setCurrentState("打铁中");
    persona.setTalkWillingness(100);
    const std::string first = builder.buildChatMl("你好。", {});

    persona.setAffection(10);
    persona.setCurrentState("休息");
    persona.setTalkWillingness(20);
    const std::string second = builder.buildChatMl("你好。", {});

    const std::size_t jsonPos = first.find("只输出一个 JSON 对象");
    const std::size_t partnerPos = first.find("当前对话对象：");
    const std::size_t statePos = first.find("当前好感度：");
    const std::size_t lifePos = first.find("【你的人生记忆】");

    expectTrue("json_contract_present", jsonPos != std::string::npos);
    expectTrue("partner_present", partnerPos != std::string::npos);
    expectTrue("state_after_json", statePos != std::string::npos &&
                                        jsonPos != std::string::npos &&
                                        statePos > jsonPos);
    expectTrue("state_after_partner", statePos != std::string::npos &&
                                          partnerPos != std::string::npos &&
                                          statePos > partnerPos);
    expectTrue("life_memory_after_state", lifePos != std::string::npos &&
                                              statePos != std::string::npos &&
                                              lifePos > statePos);

    const std::size_t prefix = commonPrefixChars(first, second);
    expectTrue("stable_prefix_keeps_contract", prefix > partnerPos);
    expectTrue("stable_prefix_at_least_800_chars", prefix >= 800);

    if (g_failed != 0) {
        std::cout << "stage43 prefix layout: FAIL count=" << g_failed << "\n";
        return 1;
    }
    std::cout << "stage43 prefix layout: PASS\n";
    return 0;
}
