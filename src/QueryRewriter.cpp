#include "QueryRewriter.h"
#include "Tokenizer.h"

#include <iostream>
#include <sstream>
#include <string>

QueryRewriter::QueryRewriter() : engine_(nullptr) {}

QueryRewriter::QueryRewriter(ILlmEngine* engine) : engine_(engine) {}

void QueryRewriter::setEngine(ILlmEngine* engine) {
    engine_ = engine;
}

ILlmEngine* QueryRewriter::engine() const {
    return engine_;
}

std::string QueryRewriter::buildPrompt(const std::string& userInput) {
    return "请把以下问题改写成 3-5 个用于检索的关键词，用空格分隔。只输出关键词，不要解释。\n"
           "问题：" +
           userInput;
}

std::string QueryRewriter::trim(const std::string& text) {
    const std::string space = " \t\r\n";
    const std::size_t start = text.find_first_not_of(space);
    if (start == std::string::npos) {
        return std::string();
    }
    const std::size_t end = text.find_last_not_of(space);
    return text.substr(start, end - start + 1);
}

std::string QueryRewriter::firstLine(const std::string& text) {
    const std::size_t nl = text.find('\n');
    if (nl == std::string::npos) {
        return trim(text);
    }
    return trim(text.substr(0, nl));
}

void QueryRewriter::logLine(std::ostream* log, const std::string& text) {
    if (log == nullptr) {
        return;
    }
    (*log) << text << std::endl;
}

std::string QueryRewriter::parseKeywords(const std::string& text) {
    std::string line = firstLine(text);
    if (line.size() >= 2 &&
        ((line.front() == '"' && line.back() == '"') ||
         (line.front() == '`' && line.back() == '`'))) {
        line = trim(line.substr(1, line.size() - 2));
    }
    if (line.empty()) {
        return std::string();
    }
    if (isPolluted(line)) {
        return std::string();
    }
    return line;
}

bool QueryRewriter::isPolluted(const std::string& keywords) {
    const std::string line = trim(keywords);
    if (line.empty()) {
        return true;
    }
    if (Tokenizer::splitUtf8Chars(line).size() > 30) {
        return true;
    }
    if (line.find(',') != std::string::npos ||
        line.find("，") != std::string::npos ||
        line.find("。") != std::string::npos ||
        line.find("？") != std::string::npos ||
        line.find('?') != std::string::npos ||
        line.find('.') != std::string::npos) {
        return true;
    }
    if (line.find("请") != std::string::npos ||
        line.find("以下") != std::string::npos ||
        line.find("问题") != std::string::npos ||
        line.find("改写") != std::string::npos) {
        return true;
    }
    return false;
}

std::string QueryRewriter::rewrite(const std::string& userInput) const {
    const std::string cleaned = trim(userInput);
    if (cleaned.empty()) {
        std::cerr << "[警告] 查询重写失败：输入为空" << std::endl;
        return std::string();
    }
    if (engine_ == nullptr) {
        std::cerr << "[警告] 查询重写失败：未配置 LLM 引擎" << std::endl;
        return std::string();
    }
    if (!engine_->isReady()) {
        const std::string err = engine_->lastError();
        std::cerr << "[警告] 查询重写失败：引擎未就绪"
                  << (err.empty() ? std::string() : ("：" + err)) << std::endl;
        return std::string();
    }
    const std::string prompt = buildPrompt(cleaned);
    const std::string output = engine_->generateAuxiliary(prompt);
    const std::string keywords = parseKeywords(output);
    if (keywords.empty()) {
        if (!output.empty() && isPolluted(firstLine(output))) {
            std::cerr << "[警告] 查询重写输出被污染，已回退直接检索" << std::endl;
        } else {
            std::cerr << "[警告] 查询重写失败：模型返回空关键词"
                      << (output.empty() ? std::string() : (" raw=[" + firstLine(output) + "]"))
                      << std::endl;
        }
        return std::string();
    }
    return keywords;
}

QueryRewriter::SearchResult QueryRewriter::search(
    const KnowledgeBase& knowledgeBase,
    const std::string& userInput,
    int topK,
    bool enableRewrite,
    std::ostream* log) const {
    SearchResult result;
    result.originalQuery = userInput;
    result.rewrittenQuery = userInput;
    result.rewritten = false;
    result.originalTopScore = 0;

    result.hits = knowledgeBase.search(userInput, topK);
    if (!result.hits.empty()) {
        result.originalTopScore = result.hits.front().score;
    }

    if (!enableRewrite) {
        return result;
    }
    if (result.originalTopScore >= kScoreThreshold) {
        logLine(log, "[查询重写] 精确命中 score=" +
                         std::to_string(result.originalTopScore) + "，跳过重写");
        return result;
    }
    if (engine_ == nullptr || !engine_->isReady()) {
        logLine(log, "[查询重写] 引擎未就绪，退回直接检索");
        return result;
    }

    const std::string keywords = rewrite(userInput);
    if (keywords.empty()) {
        logLine(log, "[查询重写] 重写失败或返回空，退回直接检索");
        return result;
    }

    result.raw = keywords;
    result.rewrittenQuery = keywords;
    result.rewritten = true;
    logLine(log, "[查询重写] 触发重写 query=[" + userInput + "] keywords=[" +
                     keywords + "]");

    const std::vector<KnowledgeBase::Hit> rewrittenHits =
        knowledgeBase.search(keywords, topK);
    if (rewrittenHits.empty()) {
        logLine(log, "[查询重写] 重写后仍无命中，退回直接检索");
        return result;
    }
    result.hits = rewrittenHits;
    return result;
}
