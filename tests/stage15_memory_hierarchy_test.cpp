#include "DebugCommands.h"
#include "KnowledgeBase.h"
#include "MemoryBank.h"
#include "PromptBuilder.h"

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

bool layerHas(const MemoryBank& bank, MemoryBank::Layer layer, const std::string& needle) {
    const std::size_t n =
        layer == MemoryBank::Layer::Hot
            ? bank.hotSize()
            : (layer == MemoryBank::Layer::Warm ? bank.warmSize() : bank.coldSize());
    for (std::size_t i = 0; i < n; ++i) {
        const std::string text =
            layer == MemoryBank::Layer::Hot
                ? bank.hotText(i)
                : (layer == MemoryBank::Layer::Warm ? bank.warmText(i) : bank.coldText(i));
        if (text.find(needle) != std::string::npos) {
            return true;
        }
    }
    return false;
}

}

int main() {
    std::filesystem::create_directories("testdata");
    MemoryBank bank("mayor", "testdata");
    bank.clear();
    expectTrue("start_empty", bank.size() == 0 && bank.hotSize() == 0);

    for (int round = 1; round <= 30; ++round) {
        std::ostringstream user;
        std::ostringstream assistant;
        user << "第" << round << "轮闲聊天气";
        assistant << "第" << round << "轮回了句好的";
        if (round == 1) {
            user.str("碎星剑还在村口吗");
            assistant.str("碎星剑收在仓库里");
        } else if (round == 12) {
            user.str("苹果园今年结果了吗");
            assistant.str("苹果园结了不少果");
        } else if (round == 30) {
            user.str("今晚要守夜吗");
            assistant.str("今晚不用守夜");
        }
        expectTrue(("append_user_" + std::to_string(round)).c_str(),
                   bank.appendMemory("user", user.str(), "平静"));
        expectTrue(("append_ai_" + std::to_string(round)).c_str(),
                   bank.appendMemory("assistant", assistant.str(), "平静"));
    }

    std::cout << "after 30 rounds size=" << bank.size()
              << " hot=" << bank.hotSize()
              << " warm=" << bank.warmSize()
              << " cold=" << bank.coldSize()
              << " turn=" << bank.currentTurn() << "\n";
    std::cout << bank.formatLayerDump(MemoryBank::Layer::Hot) << "\n";
    std::cout << bank.formatLayerDump(MemoryBank::Layer::Warm) << "\n";
    std::cout << bank.formatLayerDump(MemoryBank::Layer::Cold) << "\n";

    expectTrue("hot_window_10", bank.hotSize() == 10);
    expectTrue("warm_capped_20", bank.warmSize() == 20);
    expectTrue("cold_triggered", bank.coldSize() > 0);
    expectTrue("legacy_size_60", bank.size() == 60);
    expectTrue("hot_has_latest", layerHas(bank, MemoryBank::Layer::Hot, "今晚"));
    expectTrue("hot_drops_star", !layerHas(bank, MemoryBank::Layer::Hot, "碎星"));
    expectTrue("old_star_not_hot",
               layerHas(bank, MemoryBank::Layer::Warm, "碎星") ||
                   layerHas(bank, MemoryBank::Layer::Cold, "碎星"));

    const std::vector<MemoryBank::Hit> hotHits = bank.search("今晚守夜");
    std::cout << "search 今晚守夜 count=" << hotHits.size();
    if (!hotHits.empty()) {
        std::cout << " layer=" << hotHits[0].layerLabel
                  << " text=[" << hotHits[0].text << "]";
    }
    std::cout << "\n";
    expectTrue("search_prefers_hot",
               !hotHits.empty() && hotHits[0].layer == MemoryBank::Layer::Hot);

    const std::vector<MemoryBank::Hit> starHits = bank.search("碎星剑");
    std::cout << "search 碎星剑 count=" << starHits.size();
    if (!starHits.empty()) {
        std::cout << " layer=" << starHits[0].layerLabel
                  << " text=[" << starHits[0].text << "]";
    }
    std::cout << "\n";
    expectTrue("search_star_not_hot",
               !starHits.empty() && starHits[0].layer != MemoryBank::Layer::Hot);

    PromptBuilder builder;
    builder.setMemoryBank(&bank);
    KnowledgeBase::Hit kbHit;
    kbHit.sentence = "村里果园以苹果闻名";
    kbHit.source = "world.txt";
    kbHit.score = 4;
    kbHit.layerLabel = "世界常识";
    std::vector<KnowledgeBase::Hit> kbHits;
    kbHits.push_back(kbHit);
    const std::string prompt = builder.buildChatMl("还记得碎星剑吗", kbHits);
    std::cout << "===== hierarchy prompt =====\n" << prompt << "===== end =====\n";
    expectTrue("prompt_has_hot_label", prompt.find("【最近发生】") != std::string::npos);
    expectTrue("prompt_has_hot_prefix", prompt.find("记得：") != std::string::npos);
    expectTrue("prompt_cold_fallback_without_tool",
               prompt.find("【模糊的记忆】") != std::string::npos);
    const std::string weatherPrompt = builder.buildChatMl("闲聊天气", kbHits);
    std::cout << "===== weather prompt =====\n" << weatherPrompt << "===== end =====\n";
    expectTrue("prompt_has_warm_on_hit",
               weatherPrompt.find("【之前的印象】") != std::string::npos);
    expectTrue("prompt_has_warm_prefix",
               weatherPrompt.find("隐约记得：") != std::string::npos);

    MemoryBank weightBank("farmer", "testdata");
    weightBank.clear();
    expectTrue("fear_seed",
               weightBank.appendMemory("user", "我害怕碎星会伤人", "恐惧"));
    expectTrue("fear_weight", weightBank.hotWeight(0) >= 0.89);
    expectTrue("happy_weight", MemoryBank::weightFromEmotion("高兴") >= 0.79);
    for (int i = 1; i <= 10; ++i) {
        std::ostringstream oss;
        oss << "平静闲聊" << i;
        weightBank.appendMemory("user", oss.str(), "平静");
    }
    std::cout << "after 10 calm hot=" << weightBank.hotSize()
              << " dump=\n" << weightBank.formatLayerDump(MemoryBank::Layer::Hot) << "\n";
    expectTrue("high_weight_still_hot",
               layerHas(weightBank, MemoryBank::Layer::Hot, "碎星会伤人"));
    expectTrue("high_weight_hot_gt_window", weightBank.hotSize() > 10);

    for (int i = 11; i <= 21; ++i) {
        std::ostringstream oss;
        oss << "平静闲聊" << i;
        weightBank.appendMemory("user", oss.str(), "平静");
    }
    std::cout << "after extra calm hot=" << weightBank.hotSize()
              << " warm=" << weightBank.warmSize() << "\n"
              << weightBank.formatLayerDump(MemoryBank::Layer::Hot) << "\n"
              << weightBank.formatLayerDump(MemoryBank::Layer::Warm) << "\n";
    expectTrue("high_weight_eventually_warm",
               layerHas(weightBank, MemoryBank::Layer::Warm, "碎星会伤人"));
    expectTrue("high_weight_left_hot",
               !layerHas(weightBank, MemoryBank::Layer::Hot, "碎星会伤人"));

    MemoryBank* bankPtr = &bank;
    std::string personaPath;
    bool personaLoaded = false;
    DebugContext ctx;
    ctx.memoryBank = bankPtr;
    ctx.personaDir = "testdata/personas";
    ctx.promptBuilder = &builder;
    DebugCommands debug(ctx);
    const std::string hotDump = debug.execute("/memory hot");
    const std::string warmDump = debug.execute("/memory warm");
    const std::string coldDump = debug.execute("/memory cold");
    std::cout << "===== /memory hot =====\n" << hotDump << "\n";
    std::cout << "===== /memory warm =====\n" << warmDump << "\n";
    std::cout << "===== /memory cold =====\n" << coldDump << "\n";
    expectTrue("cmd_hot", hotDump.find("热记忆") != std::string::npos);
    expectTrue("cmd_warm", warmDump.find("温记忆") != std::string::npos);
    expectTrue("cmd_cold", coldDump.find("冷记忆") != std::string::npos);
    const std::string compressed = debug.execute("/memory compress");
    std::cout << "compress=[" << compressed << "]\n";
    expectTrue("cmd_compress",
               compressed.find("热=") != std::string::npos &&
                   compressed.find("温=") != std::string::npos);

    MemoryBank reloaded("mayor", "testdata");
    expectTrue("reload_ok", reloaded.load());
    expectTrue("reload_hot", reloaded.hotSize() == bank.hotSize());
    expectTrue("reload_warm", reloaded.warmSize() == bank.warmSize());
    expectTrue("reload_cold", reloaded.coldSize() == bank.coldSize());

    if (g_failed != 0) {
        std::cout << "stage15 memory hierarchy: FAIL count=" << g_failed << "\n";
        return 1;
    }
    std::cout << "stage15 memory hierarchy: PASS\n";
    return 0;
}
