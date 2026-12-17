#include "FeatureFlags.h"
#include "KnowledgeBase.h"
#include "LlamaCppEngine.h"
#include "LlmConfig.h"
#include "PromptBuilder.h"

#include <cstdlib>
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

bool contains(const std::string& haystack, const std::string& needle) {
    return haystack.find(needle) != std::string::npos;
}

}  // namespace

int main() {
    std::cout << "===== 1. LlmConfig RP defaults =====\n";
    LlmConfig defaults;
    expectTrue("default_nctx_8192", defaults.nCtx == 8192);
    expectTrue("default_npredict_512", defaults.nPredict == 512);

    const PromptBuilder::Budget b8192 = PromptBuilder::computeBudget(8192, 512);
    std::cout << "nCtx=8192 total=" << b8192.total
              << " generation=" << b8192.generation << "\n";
    expectTrue("total_75pct_8192", b8192.total == 6144);
    expectTrue("generation_reserved_512", b8192.generation == 512);

    LlmConfig fromEnv = LlmConfig::fromEnvOrDefaults();
    expectTrue("from_env_default_nctx", fromEnv.nCtx == 8192);
    expectTrue("from_env_default_npredict", fromEnv.nPredict == 512);

    ::setenv("EDAI_N_CTX", "4096", 1);
    ::setenv("EDAI_N_PREDICT", "256", 1);
    const LlmConfig overridden = LlmConfig::fromEnvOrDefaults();
    expectTrue("env_overrides_nctx", overridden.nCtx == 4096);
    expectTrue("env_overrides_npredict", overridden.nPredict == 256);
    ::unsetenv("EDAI_N_CTX");
    ::unsetenv("EDAI_N_PREDICT");

    ::setenv("EDAI_N_CTX", "32", 1);
    ::setenv("EDAI_N_PREDICT", "0", 1);
    const LlmConfig clamped = LlmConfig::fromEnvOrDefaults();
    expectTrue("nctx_under_64_fallback_2048", clamped.nCtx == 2048);
    expectTrue("npredict_under_1_fallback_256", clamped.nPredict == 256);
    ::unsetenv("EDAI_N_CTX");
    ::unsetenv("EDAI_N_PREDICT");

    std::cout << "===== 2. FeatureFlags enableBrevityHint =====\n";
    FeatureFlags flags;
    expectTrue("brevity_default_off", !flags.enableBrevityHint);
    expectTrue("describe_has_brevity_off", contains(flags.describe(), "brevity=off"));

    ::setenv("EDAI_ENABLE_BREVITY_HINT", "1", 1);
    const FeatureFlags fromHint = FeatureFlags::fromEnv();
    expectTrue("env_enables_brevity", fromHint.enableBrevityHint);
    expectTrue("describe_has_brevity_on", contains(fromHint.describe(), "brevity=on"));
    ::unsetenv("EDAI_ENABLE_BREVITY_HINT");

    std::cout << "===== 3. PromptBuilder brevity hint =====\n";
    const std::string hint = "保持回答简洁，内心戏不要超过 2 句话，总长度控制在 100 字以内。";
    LlmConfig cfg;
    PromptBuilder builder(cfg);
    const std::vector<KnowledgeBase::Hit> hits;

    FeatureFlags off;
    off.enableBrevityHint = false;
    builder.setFlags(off);
    const std::string without = builder.buildChatMl("你好", hits);
    expectTrue("hint_absent_when_off", !contains(without, hint));

    FeatureFlags on;
    on.enableBrevityHint = true;
    builder.setFlags(on);
    const std::string withHint = builder.buildChatMl("你好", hits);
    expectTrue("hint_present_when_on", contains(withHint, hint));
    const std::size_t hintPos = withHint.find(hint);
    const std::size_t sysEnd = withHint.find("<|im_end|>");
    expectTrue("hint_inside_system",
               hintPos != std::string::npos && sysEnd != std::string::npos &&
                   hintPos < sysEnd);

    std::cout << "===== 4. KV prefix commonPrefixLength =====\n";
    const std::vector<int> a = {1, 2, 3, 4, 5};
    const std::vector<int> b = {1, 2, 3, 9, 8};
    const std::vector<int> c = {9, 8, 7};
    const std::vector<int> empty;
    expectTrue("prefix_shared_3", LlamaCppEngine::commonPrefixLength(a, b) == 3);
    expectTrue("prefix_none", LlamaCppEngine::commonPrefixLength(a, c) == 0);
    expectTrue("prefix_empty", LlamaCppEngine::commonPrefixLength(a, empty) == 0);
    expectTrue("prefix_identical", LlamaCppEngine::commonPrefixLength(a, a) == 5);
    expectTrue("prefix_shorter_b",
               LlamaCppEngine::commonPrefixLength(a, std::vector<int>{1, 2}) == 2);

    if (g_failed != 0) {
        std::cout << "17.6 rp optimization: FAIL count=" << g_failed << "\n";
        return 1;
    }
    std::cout << "17.6 rp optimization: PASS\n";
    return 0;
}
