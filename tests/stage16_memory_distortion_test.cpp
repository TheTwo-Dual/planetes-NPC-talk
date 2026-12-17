#include "Entity.h"
#include "KnowledgeBase.h"
#include "MemoryBank.h"
#include "MockLlmEngine.h"
#include "PromptBuilder.h"
#include "ResponseGenerator.h"

#include <chrono>
#include <filesystem>
#include <iostream>
#include <sstream>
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
    std::filesystem::create_directories("testdata");
    MemoryBank bank("mayor", "testdata");
    bank.clear();
    bank.setCurrentSpeaker("player");
    bank.setCurrentAppearance("100");

    for (int round = 1; round <= 30; ++round) {
        std::ostringstream user;
        std::ostringstream assistant;
        user << "第" << round << "轮闲聊天气";
        assistant << "第" << round << "轮回了句好的";
        if (round == 1) {
            user.str("碎星剑还在村口吗");
            assistant.str("碎星剑收在仓库里");
        } else if (round == 30) {
            user.str("今晚要守夜吗");
            assistant.str("今晚不用守夜");
        }
        expectTrue(("append_user_" + std::to_string(round)).c_str(),
                   bank.appendMemory("user", user.str(), "平静", "100"));
        expectTrue(("append_ai_" + std::to_string(round)).c_str(),
                   bank.appendMemory("assistant", assistant.str(), "平静", "100"));
    }

    std::cout << "after 30 rounds hot=" << bank.hotSize()
              << " warm=" << bank.warmSize()
              << " cold=" << bank.coldSize() << "\n";
    expectTrue("cold_ready", bank.coldSize() > 0);

    LlmConfig config;
    config.nCtx = 512;
    PromptBuilder builder(config);
    builder.setMemoryBank(&bank);

    Entity partner;
    partner.id = "player";
    partner.name = "旅人阿宁";
    partner.appearanceID = "100";
    builder.setDialoguePartner(partner);

    const std::string hotPrompt = builder.buildChatMl("今晚要守夜吗", sampleHits());
    std::cout << "===== hot prompt =====\n" << hotPrompt << "===== end =====\n";
    expectTrue("hot_has_remember_prefix", hotPrompt.find("记得：") != std::string::npos);
    expectTrue("hot_has_recent_label", hotPrompt.find("【最近发生】") != std::string::npos);
    expectTrue("cold_absent_without_tool",
               hotPrompt.find("【模糊的记忆】") == std::string::npos &&
                   hotPrompt.find("模糊印象：") == std::string::npos);
    expectTrue("prompt_has_partner",
               hotPrompt.find("当前对话对象") != std::string::npos &&
                   hotPrompt.find("旅人阿宁") != std::string::npos &&
                   hotPrompt.find("id=player") != std::string::npos);
    expectTrue("prompt_no_player_word",
               hotPrompt.find("和玩家说话") == std::string::npos &&
                   hotPrompt.find("给玩家物品") == std::string::npos &&
                   hotPrompt.find("只回答玩家") == std::string::npos);
    expectTrue("token_budget_hot",
               builder.lastMemoryTokens() <= static_cast<int>(config.nCtx * 0.3));

    const std::string warmPrompt = builder.buildChatMl("闲聊天气", sampleHits());
    std::cout << "===== warm prompt =====\n" << warmPrompt << "===== end =====\n";
    expectTrue("warm_injected_on_hit",
               warmPrompt.find("【之前的印象】") != std::string::npos &&
                   warmPrompt.find("隐约记得：") != std::string::npos);
    expectTrue("warm_still_no_cold",
               warmPrompt.find("【模糊的记忆】") == std::string::npos);
    expectTrue("token_budget_warm",
               builder.lastMemoryTokens() <= static_cast<int>(config.nCtx * 0.3));

    const MemoryBank::PromptInjection coldInj =
        bank.buildPromptInjection("碎星剑", config.nCtx, true, "100");
    std::cout << "===== cold injection =====\n" << coldInj.text << "\n===== end =====\n";
    expectTrue("cold_has_fuzzy_prefix",
               coldInj.hasCold &&
                   coldInj.text.find("模糊印象：") != std::string::npos);
    expectTrue("cold_forbids_certainty",
               coldInj.text.find("不要用肯定、确凿的语气") != std::string::npos);
    expectTrue("cold_token_cap", coldInj.tokens <= static_cast<int>(config.nCtx * 0.3));

    partner.appearanceID = "102";
    builder.setDialoguePartner(partner);
    bank.setCurrentAppearance("102");
    const std::string mistakenPrompt =
        builder.buildChatMl("还记得碎星剑吗", sampleHits(), nullptr, nullptr, std::string(),
                            nullptr, nullptr, "search_memory");
    std::cout << "===== mistaken prompt =====\n" << mistakenPrompt << "===== end =====\n";
    expectTrue("mistaken_identity",
               mistakenPrompt.find(
                   "你看着面前的人，觉得面容有些熟悉，但不敢确认，你似乎把他认成了另一个人。") !=
                   std::string::npos);
    expectTrue("mistaken_has_cold",
               mistakenPrompt.find("模糊印象：") != std::string::npos);
    expectTrue("token_budget_mistaken",
               builder.lastMemoryTokens() <= static_cast<int>(config.nCtx * 0.3));

    partner.appearanceID = "100";
    builder.setDialoguePartner(partner);
    bank.setCurrentAppearance("100");
    MockLlmEngine mock;
    mock.setStreamDelay(std::chrono::milliseconds(0));
    mock.enqueueReply("{\"action\": \"search_memory\", \"query\": \"碎星\"}");
    mock.enqueueReply("我记得碎星剑。");
    ResponseGenerator generator(7, &mock, builder);
    generator.setMemoryBank(&bank);
    const ResponseGenerator::GenerateResult result =
        generator.generateWithContext("还记得碎星剑吗", sampleHits());
    std::cout << "tool prompt cold="
              << (result.prompt.find("模糊印象：") != std::string::npos) << "\n";
    std::cout << "final=[" << result.text << "]\n";
    expectTrue("tool_triggered", result.usedMemoryTool);
    expectTrue("tool_injects_cold",
               result.prompt.find("模糊印象：") != std::string::npos ||
                   result.recalledMemories.find("碎星") != std::string::npos);

    expectTrue("near_faces", MemoryBank::appearancesNear("100", "102"));
    expectTrue("far_faces", !MemoryBank::appearancesNear("100", "210"));
    expectTrue("same_face_not_near", !MemoryBank::appearancesNear("100", "100"));

    if (g_failed != 0) {
        std::cout << "stage16 memory distortion: FAIL count=" << g_failed << "\n";
        return 1;
    }
    std::cout << "stage16 memory distortion: PASS\n";
    return 0;
}
