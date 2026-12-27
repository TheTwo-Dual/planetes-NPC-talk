#include "ContextTrace.h"
#include "InputValidator.h"
#include "KnowledgeBase.h"
#include "LlmConfig.h"
#include "MemoryBank.h"
#include "MemoryFacts.h"
#include "Persona.h"
#include "PromptBuilder.h"
#include "RelationshipBook.h"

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

}  // namespace

int main() {
    expectTrue("persona_schema_version",
               Persona::kSchemaVersion == edai::schema::kPersona);
    expectTrue("memory_bank_schema_version",
               MemoryBank::kSchemaVersion == edai::schema::kMemoryBank);
    expectTrue("memory_facts_schema_version",
               MemoryFacts::kSchemaVersion == edai::schema::kMemoryFacts);
    expectTrue("relationship_schema_version",
               RelationshipBook::kSchemaVersion == edai::schema::kRelationshipBook);
    expectTrue("context_trace_schema_version",
               edai::ContextTrace::kSchemaVersion == edai::schema::kContextTrace);

    LlmConfig config;
    config.nCtx = 2048;
    config.nPredict = 256;
    PromptBuilder builder(config);
    const std::string prompt = builder.buildChatMl("你好", {});
    const edai::ContextTrace& trace = builder.lastContextTrace();

    expectTrue("trace_nctx", trace.nCtx == 2048);
    expectTrue("trace_budget_total", trace.budgetTotal > 0);
    expectTrue("trace_prompt_tokens_match",
               trace.promptTokens == PromptBuilder::estimateTokens(prompt));
    expectTrue("trace_input_tokens_match",
               trace.inputTokens ==
                   PromptBuilder::estimateTokens(
                       InputValidator::neutralizeChatMl("你好")));
    expectTrue("trace_section_count", trace.sections.size() == 21);
    expectTrue("trace_format_has_persona_state",
               edai::formatContextTrace(trace).find("PersonaState") !=
                   std::string::npos);
    expectTrue("trace_format_has_user_input",
               edai::formatContextTrace(trace).find("UserInput") != std::string::npos);

    const edai::ContextSectionTrace* life =
        trace.find(edai::ContextSectionKind::LifeMemory);
    expectTrue("trace_empty_section_reason",
               life != nullptr && !life->included &&
                   life->trimReason == edai::ContextTrimReason::Empty);
    const edai::ContextSectionTrace* emote =
        trace.find(edai::ContextSectionKind::EmoteInstruction);
    expectTrue("trace_disabled_section_reason",
               emote != nullptr && !emote->included &&
                   emote->trimReason == edai::ContextTrimReason::Disabled);

    const edai::ContextSectionTrace* safety =
        trace.find(edai::ContextSectionKind::SafetyHeader);
    expectTrue("trace_safety_present", safety != nullptr && safety->included);
    expectTrue("trace_safety_is_hard",
               safety != nullptr && safety->priority == edai::ContextPriority::Hard);

    const edai::ContextSectionTrace* user =
        trace.find(edai::ContextSectionKind::UserInput);
    expectTrue("trace_user_present", user != nullptr && user->included);
    expectTrue("trace_user_tokens", user != nullptr && user->finalTokens > 0);
    expectTrue("trace_user_matches_input",
               user != nullptr && user->finalTokens == trace.inputTokens);

    PromptBuilder second(config);
    const std::string secondPrompt = second.buildChatMl("你好", {});
    expectTrue("trace_does_not_change_prompt", prompt == secondPrompt);

    LlmConfig small;
    small.nCtx = 1024;
    small.nPredict = 256;
    PromptBuilder trimBuilder(small);
    std::string longInput;
    for (int i = 0; i < 400; ++i) {
        longInput += "你";
    }
    const std::string trimmedPrompt = trimBuilder.buildChatMl(longInput, {});
    const edai::ContextTrace& trimTrace = trimBuilder.lastContextTrace();
    const edai::ContextSectionTrace* trimmedUser =
        trimTrace.find(edai::ContextSectionKind::UserInput);
    expectTrue("trim_hard_cap", trimTrace.hardCap);
    expectTrue("trim_user_section_present",
               trimmedUser != nullptr && trimmedUser->included);
    expectTrue("trim_user_was_truncated",
               trimmedUser != nullptr && trimmedUser->truncated());
    expectTrue("trim_user_reason",
               trimmedUser != nullptr &&
                   trimmedUser->trimReason == edai::ContextTrimReason::ModuleBudget);
    expectTrue("trim_prompt_tokens_match",
               trimTrace.promptTokens == PromptBuilder::estimateTokens(trimmedPrompt));

    std::vector<KnowledgeBase::Hit> hits;
    for (int i = 0; i < 3; ++i) {
        KnowledgeBase::Hit hit;
        for (int j = 0; j < 600; ++j) {
            hit.sentence += "你";
        }
        hit.source = "stage37";
        hit.score = 10;
        hits.push_back(hit);
    }
    PromptBuilder refBuilder(small);
    refBuilder.buildChatMl("查询", hits);
    const edai::ContextTrace& refTrace = refBuilder.lastContextTrace();
    const edai::ContextSectionTrace* refs =
        refTrace.find(edai::ContextSectionKind::References);
    expectTrue("references_section_present", refs != nullptr);
    expectTrue("references_was_trimmed",
               refs != nullptr && (refs->truncated() || !refs->included));
    expectTrue("references_reason",
               refs != nullptr &&
                   refs->trimReason != edai::ContextTrimReason::None);

    std::cout << edai::formatContextTrace(trace);
    std::cout << (g_failed == 0 ? "stage37 P0 contract: PASS\n"
                                : "stage37 P0 contract: FAIL\n");
    return g_failed == 0 ? 0 : 1;
}
