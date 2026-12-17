#include "DebugCommands.h"
#include "FeatureFlags.h"
#include "MemoryBank.h"
#include "MemorySummarizer.h"
#include "MockLlmEngine.h"
#include "Tokenizer.h"

#include <cstdlib>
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

bool contains(const std::string& haystack, const std::string& needle) {
    return haystack.find(needle) != std::string::npos;
}

std::size_t utf8Len(const std::string& text) {
    return Tokenizer::splitUtf8Chars(text).size();
}

bool allLayerWithin(const MemoryBank& bank, MemoryBank::Layer layer, std::size_t maxChars) {
    const std::size_t n =
        layer == MemoryBank::Layer::Hot
            ? bank.hotSize()
            : (layer == MemoryBank::Layer::Warm ? bank.warmSize() : bank.coldSize());
    for (std::size_t i = 0; i < n; ++i) {
        const std::string text =
            layer == MemoryBank::Layer::Hot
                ? bank.hotText(i)
                : (layer == MemoryBank::Layer::Warm ? bank.warmText(i) : bank.coldText(i));
        if (utf8Len(text) > maxChars) {
            std::cout << "oversize layer=" << MemoryBank::layerLabel(layer)
                      << " i=" << i << " len=" << utf8Len(text)
                      << " text=[" << text << "]\n";
            return false;
        }
    }
    return true;
}

void fillThirtyRounds(MemoryBank* bank) {
    for (int round = 1; round <= 30; ++round) {
        std::ostringstream user;
        std::ostringstream assistant;
        user << "第" << round << "轮闲聊天气和村口的苹果园收成";
        assistant << "第" << round << "轮回了句好的，记得看着果园";
        bank->appendMemory("user", user.str(), "平静");
        bank->appendMemory("assistant", assistant.str(), "平静");
    }
}

}

int main() {
    std::filesystem::create_directories("testdata/stage21");

    const std::string longText =
        "玩家说碎星剑还放在村口仓库，镇长答应今晚亲自去看一眼，顺便问问苹果园今年的收成。";
    expectTrue("warm_prompt_limit",
               contains(MemorySummarizer::buildWarmPrompt(longText), "不超过 30 字"));
    expectTrue("cold_prompt_limit",
               contains(MemorySummarizer::buildColdPrompt(longText), "不超过 15 字"));
    expectTrue("warm_prompt_source",
               contains(MemorySummarizer::buildWarmPrompt(longText), "原文：" + longText));
    expectTrue("parse_rejects_echo",
               MemorySummarizer::parseSummary("请把以下记忆压缩成一句摘要", 30).empty());
    expectTrue("parse_rejects_oversize",
               MemorySummarizer::parseSummary(longText, 15).empty());
    expectTrue("clamp_utf8_15",
               utf8Len(MemorySummarizer::clampUtf8(longText, 15)) == 15);

    MockLlmEngine mock;
    mock.setStreamDelay(std::chrono::milliseconds(0));
    MemorySummarizer summarizer(&mock);

    const std::string mockWarm = summarizer.summarizeWarm(longText);
    const std::string mockCold = summarizer.summarizeCold(longText);
    std::cout << "mock warm=[" << mockWarm << "] len=" << utf8Len(mockWarm) << "\n";
    std::cout << "mock cold=[" << mockCold << "] len=" << utf8Len(mockCold) << "\n";
    expectTrue("mock_warm_not_empty", !mockWarm.empty());
    expectTrue("mock_cold_not_empty", !mockCold.empty());
    expectTrue("mock_warm_le_30", utf8Len(mockWarm) <= 30);
    expectTrue("mock_cold_le_15", utf8Len(mockCold) <= 15);
    expectTrue("mock_used_engine", mock.generateCount() >= 2);

    MemoryBank llmBank("stage21_llm", "testdata/stage21");
    llmBank.clear();
    llmBank.setEnableLlmSummary(true);
    int warmCalls = 0;
    int coldCalls = 0;
    llmBank.setWarmSummarizer([&](const std::string& text) {
        ++warmCalls;
        return summarizer.summarizeWarm(text);
    });
    llmBank.setColdSummarizer([&](const std::string& text) {
        ++coldCalls;
        return summarizer.summarizeCold(text);
    });
    fillThirtyRounds(&llmBank);
    std::cout << "llm 30 rounds hot=" << llmBank.hotSize()
              << " warm=" << llmBank.warmSize()
              << " cold=" << llmBank.coldSize()
              << " warmCalls=" << warmCalls
              << " coldCalls=" << coldCalls << "\n";
    std::cout << llmBank.formatLayerDump(MemoryBank::Layer::Warm) << "\n";
    std::cout << llmBank.formatLayerDump(MemoryBank::Layer::Cold) << "\n";
    expectTrue("llm_hot_window", llmBank.hotSize() == 10);
    expectTrue("llm_warm_capped", llmBank.warmSize() == 20);
    expectTrue("llm_cold_triggered", llmBank.coldSize() > 0);
    expectTrue("llm_warm_calls", warmCalls > 0);
    expectTrue("llm_cold_calls", coldCalls > 0);
    expectTrue("llm_warm_le_30",
               allLayerWithin(llmBank, MemoryBank::Layer::Warm, 30));
    expectTrue("llm_cold_le_15",
               allLayerWithin(llmBank, MemoryBank::Layer::Cold, 15));

    MemoryBank ruleBank("stage21_rule", "testdata/stage21");
    ruleBank.clear();
    int ignoredWarm = 0;
    ruleBank.setEnableLlmSummary(false);
    ruleBank.setWarmSummarizer([&](const std::string&) {
        ++ignoredWarm;
        return std::string("不该走LLM");
    });
    ruleBank.setColdSummarizer([&](const std::string&) {
        ++ignoredWarm;
        return std::string("不该走LLM");
    });
    fillThirtyRounds(&ruleBank);
    std::cout << "rule 30 rounds hot=" << ruleBank.hotSize()
              << " warm=" << ruleBank.warmSize()
              << " cold=" << ruleBank.coldSize()
              << " ignored=" << ignoredWarm << "\n";
    expectTrue("rule_hot_window", ruleBank.hotSize() == 10);
    expectTrue("rule_warm_capped", ruleBank.warmSize() == 20);
    expectTrue("rule_cold_triggered", ruleBank.coldSize() > 0);
    expectTrue("rule_skips_llm", ignoredWarm == 0);
    expectTrue("rule_cold_prefix",
               contains(ruleBank.coldText(0), "曾记得："));

    FeatureFlags flags;
    expectTrue("flag_default_on", flags.enableLlmSummary);
    flags.enableLlmSummary = false;
    expectTrue("flag_can_disable", !flags.enableLlmSummary);
    ::setenv("EDAI_DISABLE_LLM_SUMMARY", "1", 1);
    const FeatureFlags fromEnv = FeatureFlags::fromEnv();
    expectTrue("env_disables_summary", !fromEnv.enableLlmSummary);
    ::unsetenv("EDAI_DISABLE_LLM_SUMMARY");

    DebugContext ctx;
    ctx.engine = &mock;
    DebugCommands debug(ctx);
    mock.enqueueReply("碎星剑放在仓库");
    mock.enqueueReply("旧日村口剑");
    const std::string summaryOut = debug.execute("/memory summary_test " + longText);
    std::cout << "summary_test=[" << summaryOut << "]\n";
    expectTrue("cmd_has_warm", contains(summaryOut, "温摘要"));
    expectTrue("cmd_has_cold", contains(summaryOut, "冷摘要"));
    const std::string help = debug.execute("/help");
    expectTrue("help_has_summary_test",
               contains(help, "/memory summary_test <text>"));

    if (g_failed != 0) {
        std::cout << "stage21 llm summary: FAIL count=" << g_failed << "\n";
        return 1;
    }
    std::cout << "stage21 llm summary: PASS\n";
    return 0;
}
