#include "MemorySummarizer.h"

#include "Tokenizer.h"

#include <iostream>
#include <string>
#include <vector>

MemorySummarizer::MemorySummarizer() : engine_(nullptr) {}

MemorySummarizer::MemorySummarizer(ILlmEngine* engine) : engine_(engine) {}

void MemorySummarizer::setEngine(ILlmEngine* engine) {
    engine_ = engine;
}

ILlmEngine* MemorySummarizer::engine() const {
    return engine_;
}

std::string MemorySummarizer::buildWarmPrompt(const std::string& text) {
    return "请把以下记忆压缩成一句摘要，不超过 30 字。只输出摘要，不要解释。\n"
           "原文：" +
           text;
}

std::string MemorySummarizer::buildColdPrompt(const std::string& text) {
    return "请把以下记忆压缩成一句模糊印象，不超过 15 字。只输出摘要，不要解释。\n"
           "原文：" +
           text;
}

std::string MemorySummarizer::trim(const std::string& text) {
    const std::string space = " \t\r\n";
    const std::size_t start = text.find_first_not_of(space);
    if (start == std::string::npos) {
        return std::string();
    }
    const std::size_t end = text.find_last_not_of(space);
    return text.substr(start, end - start + 1);
}

std::string MemorySummarizer::firstLine(const std::string& text) {
    const std::size_t nl = text.find('\n');
    if (nl == std::string::npos) {
        return trim(text);
    }
    return trim(text.substr(0, nl));
}

std::string MemorySummarizer::clampUtf8(const std::string& text, std::size_t maxChars) {
    const std::vector<std::string> chars = Tokenizer::splitUtf8Chars(text);
    if (chars.size() <= maxChars) {
        return text;
    }
    std::string out;
    for (std::size_t i = 0; i < maxChars; ++i) {
        out += chars[i];
    }
    return out;
}

std::string MemorySummarizer::parseSummary(const std::string& text, std::size_t maxChars) {
    std::string line = firstLine(text);
    if (line.size() >= 2 &&
        ((line.front() == '"' && line.back() == '"') ||
         (line.front() == '`' && line.back() == '`'))) {
        line = trim(line.substr(1, line.size() - 2));
    }
    if (line.empty()) {
        return std::string();
    }
    if (isPolluted(line, maxChars)) {
        return std::string();
    }
    return clampUtf8(line, maxChars);
}

bool MemorySummarizer::isPolluted(const std::string& summary, std::size_t maxChars) {
    const std::string line = trim(summary);
    if (line.empty()) {
        return true;
    }
    if (Tokenizer::splitUtf8Chars(line).size() > maxChars) {
        return true;
    }
    if (line.find("请") != std::string::npos ||
        line.find("记忆") != std::string::npos ||
        line.find("压缩") != std::string::npos) {
        return true;
    }
    return false;
}

std::string MemorySummarizer::summarize(const std::string& text, const std::string& prompt,
                                       std::size_t maxChars, const char* kind) const {
    const std::string cleaned = trim(text);
    if (cleaned.empty()) {
        std::cerr << "[警告] " << kind << "摘要失败：输入为空" << std::endl;
        return std::string();
    }
    if (engine_ == nullptr) {
        std::cerr << "[警告] " << kind << "摘要失败：未配置 LLM 引擎" << std::endl;
        return std::string();
    }
    if (!engine_->isReady()) {
        const std::string err = engine_->lastError();
        std::cerr << "[警告] " << kind << "摘要失败：引擎未就绪"
                  << (err.empty() ? std::string() : ("：" + err)) << std::endl;
        return std::string();
    }
    const std::string output = engine_->generate(prompt);
    const std::string summary = parseSummary(output, maxChars);
    if (summary.empty()) {
        if (!output.empty() && isPolluted(firstLine(output), maxChars)) {
            std::cerr << "[警告] 摘要输出被污染，已回退规则截断" << std::endl;
        } else {
            std::cerr << "[警告] " << kind << "摘要失败：模型返回空摘要"
                      << (output.empty() ? std::string() : (" raw=[" + firstLine(output) + "]"))
                      << std::endl;
        }
        return std::string();
    }
    return summary;
}

std::string MemorySummarizer::summarizeWarm(const std::string& text) const {
    return summarize(text, buildWarmPrompt(text),
                     static_cast<std::size_t>(kWarmCharLimit), "温记忆");
}

std::string MemorySummarizer::summarizeCold(const std::string& text) const {
    return summarize(text, buildColdPrompt(text),
                     static_cast<std::size_t>(kColdCharLimit), "冷记忆");
}
