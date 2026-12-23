#include "ContextTrace.h"
#include "FeatureFlags.h"
#include "LlmConfig.h"
#include "PromptBuilder.h"

#include <iostream>
#include <string>

namespace {

int g_failed = 0;

void expectTrue(const char* name, bool ok) {
    std::cout << (ok ? "[PASS] " : "[FAIL] ") << name << "\n";
    if (!ok) {
        ++g_failed;
    }
}

std::string repeat(const std::string& unit, int count) {
    std::string out;
    for (int i = 0; i < count; ++i) {
        out += unit;
    }
    return out;
}

}  // namespace

int main() {
    expectTrue("priority_rank_low",
               edai::contextPriorityRank(edai::ContextPriority::Low) <
                   edai::contextPriorityRank(edai::ContextPriority::Normal));
    expectTrue("priority_rank_normal",
               edai::contextPriorityRank(edai::ContextPriority::Normal) <
                   edai::contextPriorityRank(edai::ContextPriority::High));
    expectTrue("priority_rank_high",
               edai::contextPriorityRank(edai::ContextPriority::High) <
                   edai::contextPriorityRank(edai::ContextPriority::Hard));

    LlmConfig config;
    config.nCtx = 1024;
    config.nPredict = 256;
    PromptBuilder builder(config);
    FeatureFlags flags;
    builder.setFlags(flags);

    const std::string emotion = repeat("焦", 3000);
    const std::string input = repeat("你", 500);
    const std::string prompt = builder.buildChatMl(input, {}, nullptr, nullptr,
                                                    emotion);
    const edai::ContextTrace& trace = builder.lastContextTrace();

    expectTrue("hard_cap_enabled", trace.hardCap);
    expectTrue("prompt_within_budget", trace.promptTokens <= trace.budgetTotal);

    const edai::ContextSectionTrace* emotionTrace =
        trace.find(edai::ContextSectionKind::Emotion);
    expectTrue("emotion_section_present", emotionTrace != nullptr);
    if (emotionTrace != nullptr) {
        expectTrue("emotion_was_trimmed",
                   emotionTrace->finalTokens < emotionTrace->rawTokens);
        expectTrue("emotion_reason_is_global_budget",
                   emotionTrace->trimReason ==
                       edai::ContextTrimReason::GlobalBudget);
        expectTrue("emotion_dropped_not_fragmented", !emotionTrace->included);
    }

    const edai::ContextSectionTrace* userTrace =
        trace.find(edai::ContextSectionKind::UserInput);
    expectTrue("user_section_present",
               userTrace != nullptr && userTrace->included);
    if (userTrace != nullptr) {
        expectTrue("user_did_not_receive_global_trim",
                   userTrace->trimReason !=
                       edai::ContextTrimReason::GlobalBudget);
    }

    expectTrue("trimmed_entries_counted", trace.trimmedEntries > 0);
    expectTrue("prompt_still_has_user",
               prompt.find("<|im_start|>user\n") != std::string::npos);

    std::vector<KnowledgeBase::Hit> hits;
    for (int i = 0; i < 3; ++i) {
        KnowledgeBase::Hit hit;
        hit.sentence = repeat("你", 600);
        hit.source = "stage41";
        hit.score = 10;
        hits.push_back(hit);
    }
    PromptBuilder refBuilder(config);
    refBuilder.setFlags(flags);
    refBuilder.buildChatMl("查询", hits);
    const edai::ContextTrace& refTrace = refBuilder.lastContextTrace();
    const edai::ContextSectionTrace* refs =
        refTrace.find(edai::ContextSectionKind::References);
    const edai::ContextSectionTrace* persona =
        refTrace.find(edai::ContextSectionKind::Persona);
    expectTrue("normal_refs_dropped", refs != nullptr && !refs->included);
    if (refs != nullptr) {
        expectTrue("normal_refs_reason_is_global_budget",
                   refs->trimReason ==
                       edai::ContextTrimReason::GlobalBudget);
    }
    expectTrue("hard_persona_survives_normal_trim",
               persona != nullptr && persona->included);
    expectTrue("normal_trim_prompt_within_budget",
               refTrace.promptTokens <= refTrace.budgetTotal);

    std::cout << (g_failed == 0 ? "stage41 priority budget: PASS\n"
                                : "stage41 priority budget: FAIL\n");
    return g_failed == 0 ? 0 : 1;
}
