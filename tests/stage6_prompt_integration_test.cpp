#include "DialogueMemory.h"
#include "KnowledgeBase.h"
#include "LlmConfig.h"
#include "PromptBuilder.h"
#include "SentimentAnalyzer.h"
#include "UserProfile.h"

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

}

int main() {
    const std::string profilePath = "testdata/stage6_prompt_profile.txt";
    {
        std::ofstream out(profilePath.c_str(), std::ios::trunc);
        out << "name=小明\ninteractions=4\n";
    }

    UserProfile profile(profilePath);
    expectTrue("load_profile", profile.load());
    profile.recordInteraction();
    expectTrue("interaction_is_5", profile.interactionCount() == 5);

    DialogueMemory memory(2);
    memory.addUser("昨天冷不冷？");
    memory.addAssistant("昨天有点凉，记得多穿一件。");
    memory.addUser("那今天呢？");
    memory.addAssistant("今天天气很好。");
    memory.addUser("会下雨吗？");
    memory.addAssistant("明天可能下雨。");
    expectTrue("window_size_4", memory.size() == 4);

    SentimentAnalyzer analyzer;
    const std::string userInput = "太棒了，我今天很开心";
    const std::string emotion = analyzer.analyze(userInput);
    std::cout << "emotion=[" << emotion << "]\n";
    expectTrue("emotion_is_happy", emotion == "愉悦");

    const std::vector<KnowledgeBase::Hit> hits = {
        {"今天天气很好", "weather.txt", 15, ""},
        {"明天可能下雨", "weather.txt", 2, ""},
        {"北京秋天比较干燥", "weather.txt", 1, ""}
    };

    PromptBuilder builder;
    const std::string prompt =
        builder.buildChatMl(userInput, hits, &profile, &memory, emotion);

    std::cout << "===== assembled ChatML prompt =====\n";
    std::cout << prompt;
    std::cout << "===== end prompt =====\n";

    const std::size_t posSystem = prompt.find("<|im_start|>system");
    const std::size_t posHistoryUser = prompt.find("<|im_start|>user\n那今天呢？");
    const std::size_t posCurrentUser = prompt.find("<|im_start|>user\n太棒了，我今天很开心");
    const std::size_t posAssistant = prompt.rfind("<|im_start|>assistant");

    expectTrue("has_system", posSystem != std::string::npos);
    expectTrue("has_history_user", posHistoryUser != std::string::npos);
    expectTrue("has_current_user", posCurrentUser != std::string::npos);
    expectTrue("has_assistant_tail", posAssistant != std::string::npos);
    expectTrue("order_system_history_current_assistant",
               posSystem < posHistoryUser &&
                   posHistoryUser < posCurrentUser &&
                   posCurrentUser < posAssistant);

    expectTrue("has_profile_snippet",
               prompt.find("你正在和当前对话对象小明交流，这是第5次。") != std::string::npos);
    expectTrue("has_emotion_line",
               prompt.find("当前对话对象现在似乎感到愉悦，请调整你的语气。") != std::string::npos);
    expectTrue("dropped_oldest_turn",
               prompt.find("昨天冷不冷？") == std::string::npos);
    expectTrue("kept_recent_history",
               prompt.find("那今天呢？") != std::string::npos &&
                   prompt.find("明天可能下雨。") != std::string::npos);
    expectTrue("has_refs",
               prompt.find("1. 今天天气很好") != std::string::npos &&
                   prompt.find("2. 明天可能下雨") != std::string::npos);
    expectTrue("profile_in_system",
               prompt.find("你正在和当前对话对象小明交流") < prompt.find("<|im_end|>"));
    expectTrue("emotion_in_system",
               prompt.find("当前对话对象现在似乎感到愉悦") < prompt.find("<|im_end|>"));

    const std::string baseline = builder.buildChatMl(userInput, hits);
    expectTrue("baseline_no_profile",
               baseline.find("你正在和当前对话对象小明交流") == std::string::npos);
    expectTrue("baseline_no_history",
               baseline.find("那今天呢？") == std::string::npos);

    if (g_failed != 0) {
        std::cout << "stage6 prompt integration: FAIL count=" << g_failed << "\n";
        return 1;
    }
    std::cout << "stage6 prompt integration: PASS\n";
    return 0;
}
