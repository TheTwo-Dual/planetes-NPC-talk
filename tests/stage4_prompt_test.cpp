#include "IntelligentCache.h"
#include "KnowledgeBase.h"
#include "LlmConfig.h"
#include "MockLlmEngine.h"
#include "PromptBuilder.h"
#include "ResponseGenerator.h"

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

}

int main() {
    LlmConfig config;
    expectTrue("nPredict_is_512", config.nPredict == 512);
    expectTrue("nCtx_is_8192", config.nCtx == 8192);
    expectTrue("nThreads_is_2", config.nThreads == 2);
    expectTrue("nGpuLayers_is_0", config.nGpuLayers == 0);

    const std::vector<KnowledgeBase::Hit> hits = {
        {"今天天气很好", "weather.txt", 15, ""},
        {"明天可能下雨", "weather.txt", 2, ""},
        {"北京秋天比较干燥", "weather.txt", 1, ""}
    };

    PromptBuilder builder(config);
    const std::string prompt = builder.buildChatMl("今天天气", hits);
    std::cout << "===== assembled ChatML prompt =====\n";
    std::cout << prompt;
    std::cout << "===== end prompt =====\n";

    expectTrue("prompt_has_system", prompt.find("<|im_start|>system") != std::string::npos);
    expectTrue("prompt_has_npc_role", prompt.find("游戏里的智能NPC助手") != std::string::npos);
    expectTrue("prompt_has_ref1", prompt.find("1. 今天天气很好") != std::string::npos);
    expectTrue("prompt_has_ref2", prompt.find("2. 明天可能下雨") != std::string::npos);
    expectTrue("prompt_has_ref3", prompt.find("3. 北京秋天比较干燥") != std::string::npos);
    expectTrue("prompt_has_user", prompt.find("<|im_start|>user\n今天天气") != std::string::npos);
    expectTrue("prompt_ends_assistant",
               prompt.find("<|im_start|>assistant\n") != std::string::npos);

    MockLlmEngine mock;
    ResponseGenerator generator(7, &mock, builder);
    std::ostringstream warn;
    generator.setWarningStream(&warn);

    const ResponseGenerator::GenerateResult llmResult =
        generator.generateWithContext("今天天气", hits);
    std::cout << "LLM mode=" << static_cast<int>(llmResult.mode)
              << " text=[" << llmResult.text << "]\n";
    std::cout << "mock lastPrompt size=" << mock.lastPrompt().size() << "\n";
    expectTrue("llm_mode", llmResult.mode == ResponseGenerator::GenerateMode::Llm);
    expectTrue("llm_uses_reference", llmResult.text.find("今天天气很好") != std::string::npos);
    expectTrue("mock_captured_prompt", mock.lastPrompt() == prompt);
    expectTrue("no_fallback_warning", warn.str().empty());

    MockLlmEngine notReady;
    notReady.setReady(false);
    ResponseGenerator fallbackEngine(7, &notReady, builder);
    std::ostringstream warnNotReady;
    fallbackEngine.setWarningStream(&warnNotReady);
    const ResponseGenerator::GenerateResult fallbackReady =
        fallbackEngine.generateWithContext("今天天气", hits);
    std::cout << "not_ready warning=[" << warnNotReady.str() << "]";
    std::cout << "not_ready text=[" << fallbackReady.text << "]\n";
    expectTrue("not_ready_fallback",
               fallbackReady.mode == ResponseGenerator::GenerateMode::FallbackTemplate);
    expectTrue("not_ready_warning",
               warnNotReady.str().find("模型加载失败，已回退到模板模式") != std::string::npos);
    expectTrue("not_ready_uses_template",
               fallbackReady.text.find("今天天气很好") != std::string::npos);

    MockLlmEngine genFail;
    genFail.setGenerateError("llama_decode 失败（生成阶段）");
    ResponseGenerator fallbackGen(7, &genFail, builder);
    std::ostringstream warnGen;
    fallbackGen.setWarningStream(&warnGen);
    const ResponseGenerator::GenerateResult fallbackInfer =
        fallbackGen.generateWithContext("今天天气", hits);
    std::cout << "infer_fail warning=[" << warnGen.str() << "]";
    expectTrue("infer_fail_fallback",
               fallbackInfer.mode == ResponseGenerator::GenerateMode::FallbackTemplate);
    expectTrue("infer_fail_warning",
               warnGen.str().find("模型推理失败，已回退到模板模式") != std::string::npos);

    ResponseGenerator noEngine(7);
    std::ostringstream warnNone;
    noEngine.setWarningStream(&warnNone);
    const ResponseGenerator::GenerateResult fallbackNone =
        noEngine.generateWithContext("今天天气", hits);
    std::cout << "no_engine warning=[" << warnNone.str() << "]";
    expectTrue("no_engine_fallback",
               fallbackNone.mode == ResponseGenerator::GenerateMode::FallbackTemplate);
    expectTrue("no_engine_warning",
               warnNone.str().find("未配置 LLM 引擎，已回退到模板模式") != std::string::npos);

    IntelligentCache cache(8, "testdata/stage4_cache.dat");
    cache.clear();
    std::ostringstream hitLog;
    cache.setHitStream(&hitLog);
    MockLlmEngine cachedMock;
    ResponseGenerator cachedGen(7, &cachedMock, builder);
    cachedGen.setCache(&cache);
    std::ostringstream warnCache;
    cachedGen.setWarningStream(&warnCache);

    const ResponseGenerator::GenerateResult firstCached =
        cachedGen.generateWithContext("今天天气", hits);
    expectTrue("cache_miss_uses_llm",
               firstCached.mode == ResponseGenerator::GenerateMode::Llm);
    expectTrue("cache_miss_two_generate", cachedMock.generateCount() == 2);
    expectTrue("cache_miss_no_hit_log", hitLog.str().empty());
    expectTrue("cache_stores_one", cache.size() == 1);

    const ResponseGenerator::GenerateResult secondCached =
        cachedGen.generateWithContext("  今天天气  ", hits);
    expectTrue("cache_hit_mode",
               secondCached.mode == ResponseGenerator::GenerateMode::Cache);
    expectTrue("cache_hit_skips_llm", cachedMock.generateCount() == 2);
    expectTrue("cache_hit_same_text", secondCached.text == firstCached.text);
    expectTrue("cache_hit_log", hitLog.str().find("[缓存命中]") != std::string::npos);
    expectTrue("cache_hit_no_fallback", warnCache.str().empty());

    if (g_failed != 0) {
        std::cout << "stage4 prompt: FAIL count=" << g_failed << "\n";
        return 1;
    }
    std::cout << "stage4 prompt: PASS\n";
    return 0;
}
