#include "KnowledgeBase.h"
#include "MockLlmEngine.h"
#include "PromptBuilder.h"
#include "ResponseGenerator.h"

#include <chrono>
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

}

int main() {
    MockLlmEngine mock;
    mock.setStreamDelay(std::chrono::milliseconds(0));

    const std::string prompt =
        "<|im_start|>system\n你是助手\n【参考资料】\n1. 今天天气很好\n<|im_end|>\n"
        "<|im_start|>user\n今天天气\n<|im_end|>\n"
        "<|im_start|>assistant\n";
    const std::string expected = mock.generate(prompt);
    expectTrue("batch_generate_non_empty", !expected.empty());

    mock.setStreamDelay(std::chrono::milliseconds(0));
    std::vector<std::string> chunks;
    std::string streamed;
    std::cout << "===== mock stream chunks =====\n";
    mock.generateStream(prompt, [&chunks, &streamed](const std::string& piece) {
        chunks.push_back(piece);
        streamed += piece;
        std::cout << "[chunk " << chunks.size() << "] " << piece << "\n";
    });
    std::cout << "===== assembled=[" << streamed << "] =====\n";

    expectTrue("stream_has_multiple_chunks", chunks.size() >= 4);
    expectTrue("stream_matches_generate", streamed == expected);
    expectTrue("stream_chunk_count_recorded",
               mock.streamChunkCount() == static_cast<int>(chunks.size()));
    expectTrue("each_chunk_non_empty", !chunks.empty() && !chunks.front().empty());

    bool allTiny = true;
    for (std::size_t i = 0; i < chunks.size(); ++i) {
        if (chunks[i].size() > 4) {
            allTiny = false;
            break;
        }
    }
    expectTrue("chunks_are_utf8_chars", allTiny);

    PromptBuilder builder;
    FeatureFlags streamFlags;
    streamFlags.enableJsonOutput = false;
    streamFlags.enableEmote = false;
    builder.setFlags(streamFlags);
    ResponseGenerator generator(7, &mock, builder);
    std::vector<std::string> genChunks;
    std::string genStreamed;
    std::cout << "===== generator stream =====\nAI: " << std::flush;
    const ResponseGenerator::GenerateResult result = generator.generateWithContext(
        "今天天气", sampleHits(), nullptr, nullptr, std::string(),
        [&genChunks, &genStreamed](const std::string& piece) {
            genChunks.push_back(piece);
            genStreamed += piece;
            std::cout << piece << std::flush;
        });
    std::cout << "\n===== end generator stream =====\n";
    expectTrue("generator_llm_mode",
               result.mode == ResponseGenerator::GenerateMode::Llm);
    expectTrue("generator_stream_matches_text", genStreamed == result.text);
    expectTrue("generator_multiple_chunks", genChunks.size() >= 4);
    expectTrue("generator_uses_reference",
               result.text.find("今天天气很好") != std::string::npos);

    MockLlmEngine failing;
    failing.setGenerateError("llama_decode 失败（生成阶段）");
    failing.setStreamDelay(std::chrono::milliseconds(0));
    std::vector<std::string> failChunks;
    failing.generateStream(prompt, [&failChunks](const std::string& piece) {
        failChunks.push_back(piece);
    });
    expectTrue("error_emits_no_chunks", failChunks.empty());
    expectTrue("error_keeps_reason",
               failing.lastError().find("llama_decode") != std::string::npos);

    if (g_failed != 0) {
        std::cout << "stage7 stream: FAIL count=" << g_failed << "\n";
        return 1;
    }
    std::cout << "stage7 stream: PASS\n";
    return 0;
}
