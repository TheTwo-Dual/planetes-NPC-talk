#include "InputValidator.h"
#include "KnowledgeBase.h"
#include "ResponseGenerator.h"
#include "Tokenizer.h"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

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

std::string joinTokens(const std::vector<std::string>& tokens) {
    std::string out;
    for (std::size_t i = 0; i < tokens.size(); ++i) {
        if (i > 0) {
            out += "/";
        }
        out += tokens[i];
    }
    return out;
}

bool writeTextFile(const fs::path& path, const std::string& content) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        return false;
    }
    out << content;
    return static_cast<bool>(out);
}

bool containsAny(const std::string& text, const std::vector<std::string>& items) {
    for (const std::string& item : items) {
        if (text.find(item) != std::string::npos) {
            return true;
        }
    }
    return false;
}

}

int main() {
    const fs::path kbDir = fs::path("testdata") / "stage3_kb";
    expectTrue("write_weather",
               writeTextFile(kbDir / "weather.txt",
                             "今天天气很好。明天可能下雨。\n"));
    expectTrue("write_fruit",
               writeTextFile(kbDir / "fruit.md",
                             "苹果是一种水果。香蕉富含钾元素。\n"));

    InputValidator validator;
    Tokenizer tokenizer;
    KnowledgeBase knowledgeBase;
    ResponseGenerator generator(42);

    expectTrue("load_kb", knowledgeBase.loadFromFolder(kbDir.string()));
    std::cout << "docs=" << knowledgeBase.documentCount()
              << " sentences=" << knowledgeBase.sentenceCount() << "\n";

    const std::vector<std::string> turns = {
        "今天天气",
        "苹果",
        "量子引力",
        "",
        "quit"
    };

    bool sawWeatherReply = false;
    bool sawFruitReply = false;
    bool sawFallback = false;
    bool emptyRejected = false;
    bool quitDetected = false;

    for (const std::string& raw : turns) {
        std::cout << "\n----- turn input=[" << raw << "] -----\n";
        const InputValidator::ValidationResult checked = validator.validate(raw);
        if (!checked.isValid) {
            std::cout << "校验失败: " << checked.errorMessage << "\n";
            if (raw.empty()) {
                emptyRejected = true;
            }
            continue;
        }
        if (checked.sanitizedInput == "quit") {
            std::cout << "检测到退出指令\n";
            quitDetected = true;
            break;
        }

        const Tokenizer::Result tokens = tokenizer.tokenize(checked.sanitizedInput);
        const std::vector<KnowledgeBase::Hit> hits =
            knowledgeBase.search(checked.sanitizedInput, 1);
        const std::string knowledge = hits.empty() ? std::string() : hits.front().sentence;
        const std::string reply = generator.generate(checked.sanitizedInput, knowledge);

        std::cout << "分词: " << joinTokens(tokens.allTokens) << "\n";
        if (hits.empty()) {
            std::cout << "检索: (无命中)\n";
        } else {
            std::cout << "检索: score=" << hits.front().score
                      << " [" << hits.front().sentence << "]\n";
        }
        std::cout << "AI: " << reply << "\n";

        if (raw == "今天天气") {
            sawWeatherReply = reply.find("今天天气很好") != std::string::npos;
        } else if (raw == "苹果") {
            sawFruitReply = reply.find("苹果是一种水果") != std::string::npos;
        } else if (raw == "量子引力") {
            sawFallback = containsAny(reply, generator.defaultReplies());
        }
    }

    expectTrue("weather_pipeline", sawWeatherReply);
    expectTrue("fruit_pipeline", sawFruitReply);
    expectTrue("unknown_fallback", sawFallback);
    expectTrue("empty_rejected", emptyRejected);
    expectTrue("quit_detected", quitDetected);

    const std::string topic = generator.extractTopic("今天天气");
    std::cout << "topic(今天天气)=[" << topic << "]\n";
    expectTrue("topic_short_query", topic == "今天天气");

    if (g_failed != 0) {
        std::cout << "stage3 integration: FAIL count=" << g_failed << "\n";
        return 1;
    }
    std::cout << "stage3 integration: PASS\n";
    return 0;
}
