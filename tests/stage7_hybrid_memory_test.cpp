#include "DialogueMemory.h"
#include "KnowledgeBase.h"
#include "LlmConfig.h"
#include "PromptBuilder.h"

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

std::vector<KnowledgeBase::Hit> sampleHits() {
    std::vector<KnowledgeBase::Hit> hits;
    KnowledgeBase::Hit a;
    a.sentence = "今天天气很好";
    a.source = "weather.txt";
    a.score = 15;
    hits.push_back(a);
    return hits;
}

void fillThreeTurns(DialogueMemory& memory) {
    memory.addUser("昨天冷不冷？");
    memory.addAssistant("昨天有点凉，记得多穿一件。");
    memory.addUser("那今天呢？");
    memory.addAssistant("今天天气很好。");
    memory.addUser("会下雨吗？");
    memory.addAssistant("明天可能下雨。");
}

}

int main() {
    const std::vector<KnowledgeBase::Hit> hits = sampleHits();
    const std::string current = "苹果好吃吗？";

    DialogueMemory windowOnly(2, MemoryMode::WINDOW_ONLY);
    fillThreeTurns(windowOnly);
    expectTrue("only_no_summaries", windowOnly.historicalSummaries().empty());

    LlmConfig onlyConfig;
    onlyConfig.memoryMode = MemoryMode::WINDOW_ONLY;
    PromptBuilder onlyBuilder(onlyConfig);
    const std::string onlyPrompt =
        onlyBuilder.buildChatMl(current, hits, nullptr, &windowOnly, std::string());
    std::cout << "===== WINDOW_ONLY prompt =====\n" << onlyPrompt
              << "===== end WINDOW_ONLY =====\n";
    expectTrue("only_no_summary_header",
               onlyPrompt.find("【历史摘要】") == std::string::npos);
    expectTrue("only_dropped_oldest_raw",
               onlyPrompt.find("昨天冷不冷") == std::string::npos);
    expectTrue("only_keeps_recent_window",
               onlyPrompt.find("会下雨吗？") != std::string::npos);

    DialogueMemory withSummary(2, MemoryMode::WINDOW_WITH_SUMMARY);
    fillThreeTurns(withSummary);
    expectTrue("summary_has_one", withSummary.historicalSummaries().size() == 1);

    LlmConfig summaryConfig;
    summaryConfig.memoryMode = MemoryMode::WINDOW_WITH_SUMMARY;
    PromptBuilder summaryBuilder(summaryConfig);
    const std::string summaryPrompt =
        summaryBuilder.buildChatMl(current, hits, nullptr, &withSummary, "平静");
    std::cout << "===== WINDOW_WITH_SUMMARY prompt =====\n" << summaryPrompt
              << "===== end WINDOW_WITH_SUMMARY =====\n";

    const std::size_t posSystem = summaryPrompt.find("<|im_start|>system");
    const std::size_t posSummary = summaryPrompt.find("【历史摘要】");
    const std::size_t posRefs = summaryPrompt.find("【参考资料】");
    const std::size_t posSystemEnd = summaryPrompt.find("<|im_end|>");
    const std::size_t posHistory = summaryPrompt.find("<|im_start|>user\n那今天呢？");
    const std::size_t posCurrent = summaryPrompt.find("<|im_start|>user\n苹果好吃吗？");

    expectTrue("summary_in_prompt", posSummary != std::string::npos);
    expectTrue("summary_in_system",
               posSystem != std::string::npos &&
                   posSummary != std::string::npos &&
                   posSystemEnd != std::string::npos &&
                   posSystem < posSummary && posSummary < posSystemEnd);
    expectTrue("summary_before_refs",
               posSummary != std::string::npos && posRefs != std::string::npos &&
                   posSummary < posRefs);
    expectTrue("summary_mentions_asked",
               summaryPrompt.find("用户之前询问了") != std::string::npos);
    expectTrue("summary_keeps_yesterday",
               summaryPrompt.find("昨天") != std::string::npos);
    expectTrue("raw_oldest_still_dropped",
               summaryPrompt.find("昨天冷不冷") == std::string::npos);
    expectTrue("emotion_line",
               summaryPrompt.find("当前对话对象现在似乎感到平静") != std::string::npos);
    expectTrue("order_system_history_current",
               posSystem < posHistory && posHistory < posCurrent);

    DialogueMemory emptySummary(2, MemoryMode::WINDOW_WITH_SUMMARY);
    emptySummary.addUser("今天天气");
    emptySummary.addAssistant("很好");
    const std::string noEvictPrompt =
        summaryBuilder.buildChatMl(current, hits, nullptr, &emptySummary, std::string());
    expectTrue("no_evict_no_summary_header",
               noEvictPrompt.find("【历史摘要】") == std::string::npos);

    if (g_failed != 0) {
        std::cout << "stage7 hybrid memory: FAIL count=" << g_failed << "\n";
        return 1;
    }
    std::cout << "stage7 hybrid memory: PASS\n";
    return 0;
}
