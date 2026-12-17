#include "DialogueMemory.h"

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

}

int main() {
    DialogueMemory windowOnly(2, MemoryMode::WINDOW_ONLY);
    expectTrue("window_only_mode",
               windowOnly.memoryMode() == MemoryMode::WINDOW_ONLY);
    windowOnly.addUser("昨天冷不冷？");
    windowOnly.addAssistant("昨天有点凉。");
    windowOnly.addUser("那今天呢？");
    windowOnly.addAssistant("今天天气很好。");
    windowOnly.addUser("会下雨吗？");
    windowOnly.addAssistant("明天可能下雨。");
    expectTrue("window_only_keeps_4", windowOnly.size() == 4);
    expectTrue("window_only_no_summary",
               windowOnly.historicalSummaries().empty());
    expectTrue("window_only_format_empty",
               windowOnly.formatHistoricalSummaries().empty());
    expectTrue("window_only_dropped_first",
               windowOnly.formatChatMl().find("昨天冷不冷") == std::string::npos);

    DialogueMemory withSummary(2, MemoryMode::WINDOW_WITH_SUMMARY);
    expectTrue("summary_mode_defaultish",
               withSummary.memoryMode() == MemoryMode::WINDOW_WITH_SUMMARY);
    withSummary.addUser("昨天冷不冷？");
    withSummary.addAssistant("昨天有点凉。");
    withSummary.addUser("那今天呢？");
    withSummary.addAssistant("今天天气很好。");
    expectTrue("two_turns_no_summary_yet",
               withSummary.historicalSummaries().empty());

    withSummary.addUser("会下雨吗？");
    withSummary.addAssistant("明天可能下雨。");
    std::cout << "summaries_after_evict count="
              << withSummary.historicalSummaries().size() << "\n";
    for (std::size_t i = 0; i < withSummary.historicalSummaries().size(); ++i) {
        std::cout << "summary[" << i << "]=[" << withSummary.historicalSummaries()[i]
                  << "]\n";
    }
    expectTrue("summary_created_on_evict",
               withSummary.historicalSummaries().size() == 1);
    expectTrue("summary_mentions_user_asked",
               withSummary.historicalSummaries()[0].find("用户之前询问了") !=
                   std::string::npos);
    expectTrue("summary_keeps_weather_keywords",
               withSummary.historicalSummaries()[0].find("昨天") != std::string::npos ||
                   withSummary.historicalSummaries()[0].find("冷") != std::string::npos);
    expectTrue("window_dropped_first_turn",
               withSummary.formatChatMl().find("昨天冷不冷") == std::string::npos);
    expectTrue("window_keeps_recent",
               withSummary.formatChatMl().find("会下雨吗？") != std::string::npos);

    const std::string formatted = withSummary.formatHistoricalSummaries();
    std::cout << "formatted=[" << formatted << "]\n";
    expectTrue("formatted_has_header",
               formatted.find("【历史摘要】") != std::string::npos);
    expectTrue("formatted_has_body",
               formatted.find("用户之前询问了") != std::string::npos);

    withSummary.addUser("苹果好吃吗？");
    withSummary.addAssistant("苹果是一种水果。");
    std::cout << "summaries_after_second_evict count="
              << withSummary.historicalSummaries().size() << "\n";
    for (std::size_t i = 0; i < withSummary.historicalSummaries().size(); ++i) {
        std::cout << "summary2[" << i << "]=[" << withSummary.historicalSummaries()[i]
                  << "]\n";
    }
    expectTrue("second_summary_appended",
               withSummary.historicalSummaries().size() == 2);
    expectTrue("second_summary_about_today",
               withSummary.historicalSummaries()[1].find("今天") != std::string::npos ||
                   withSummary.historicalSummaries()[1].find("天气") != std::string::npos);

    withSummary.clear();
    expectTrue("clear_drops_summaries", withSummary.historicalSummaries().empty());
    expectTrue("clear_drops_messages", withSummary.size() == 0);

    DialogueMemory switched(1, MemoryMode::WINDOW_ONLY);
    switched.addUser("天气怎么样");
    switched.addAssistant("很好");
    switched.addUser("明天呢");
    switched.addAssistant("可能下雨");
    expectTrue("switch_source_no_summary",
               switched.historicalSummaries().empty());

    if (g_failed != 0) {
        std::cout << "stage7 DialogueMemory: FAIL count=" << g_failed << "\n";
        return 1;
    }
    std::cout << "stage7 DialogueMemory: PASS\n";
    return 0;
}
