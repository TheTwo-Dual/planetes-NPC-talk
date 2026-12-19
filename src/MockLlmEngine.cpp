#include "MockLlmEngine.h"

#include <algorithm>
#include <thread>

bool MockLlmEngine::isReady() const {
    return ready_;
}

std::string MockLlmEngine::composeReply(const std::string& prompt) {
    const bool queued = !queuedReplies_.empty();
    const std::string plain = composePlainReply(prompt);
    const bool alreadyJson =
        plain.find('{') != std::string::npos &&
        plain.find("\"dialogue\"") != std::string::npos;
    if (queued || !jsonMode_ || plain.empty() || alreadyJson ||
        prompt.find("\"dialogue\"") == std::string::npos) {
        return plain;
    }
    return wrapJson(plain);
}

std::string MockLlmEngine::composePlainReply(const std::string& prompt) {
    lastPrompt_ = prompt;
    if (!ready_) {
        lastError_ = "MockLlmEngine 未就绪";
        return std::string();
    }
    if (!forcedError_.empty()) {
        lastError_ = forcedError_;
        return std::string();
    }

    lastError_.clear();
    if (!queuedReplies_.empty()) {
        const std::string forced = queuedReplies_.front();
        queuedReplies_.erase(queuedReplies_.begin());
        return forced;
    }
    if (prompt.find("请把以下记忆压缩成") != std::string::npos) {
        std::string source = extractSection(prompt, "原文：");
        if (source.empty()) {
            const std::size_t pos = prompt.find("原文：");
            if (pos != std::string::npos) {
                source = prompt.substr(pos + std::string("原文：").size());
            }
        }
        std::size_t take = 15;
        if (prompt.find("不超过 30 字") != std::string::npos) {
            take = 30;
        } else if (prompt.find("不超过 15 字") != std::string::npos) {
            take = 15;
        }
        const std::vector<std::string> chars = splitUtf8Chars(source);
        const std::size_t n = std::min(take, chars.size());
        std::string out;
        for (std::size_t i = 0; i < n; ++i) {
            out += chars[i];
        }
        return out;
    }
    if (prompt.find("请把以下问题改写成") != std::string::npos) {
        std::string question = extractSection(prompt, "问题：");
        if (question.empty()) {
            const std::size_t pos = prompt.find("问题：");
            if (pos != std::string::npos) {
                question = prompt.substr(pos + std::string("问题：").size());
            }
        }
        if (question.find("摩法") != std::string::npos ||
            question.find("魔法学院") != std::string::npos) {
            return "魔法学院 位置 路线";
        }
        if (question.find("火怪") != std::string::npos) {
            return "火元素 生物 弱点";
        }
        return question;
    }
    if (prompt.find("知识边界：") != std::string::npos &&
        prompt.find("超出了你的 knowledgeScope") != std::string::npos) {
        const std::string user = extractUserLine(prompt);
        const bool inScope =
            user.find("农") != std::string::npos ||
            user.find("天气") != std::string::npos ||
            user.find("地里") != std::string::npos;
        if (!inScope) {
            if (prompt.find("目不识丁") != std::string::npos) {
                return "俺大字不识几个，哪懂那些弯弯绕绕的。地里的活儿我还算明白。";
            }
            if (prompt.find("傲慢") != std::string::npos) {
                return "这种问题也来问我？不屑回答。";
            }
            return "这事儿超出我的见识了，别问我那些。";
        }
    }
    if (prompt.find("【角色记忆】") != std::string::npos ||
        prompt.find("【模糊的记忆】") != std::string::npos ||
        prompt.find("【最近发生】") != std::string::npos) {
        std::string recalled = extractSection(prompt, "【角色记忆】");
        if (recalled.empty()) {
            recalled = extractSection(prompt, "【模糊的记忆】");
        }
        if (recalled.empty()) {
            recalled = extractSection(prompt, "【最近发生】");
        }
        if (!recalled.empty()) {
            const std::string prefix = "记得：";
            if (recalled.compare(0, prefix.size(), prefix) == 0) {
                recalled = recalled.substr(prefix.size());
            }
            return "我记得：" + recalled;
        }
    }
    const std::string reference = extractFirstReference(prompt);
    if (reference.empty() || reference.find("暂无相关资料") != std::string::npos) {
        return "这块我还没听说过，你再透露点线索？";
    }
    const std::string user = extractUserLine(prompt);
    if (user.empty()) {
        return "嗯，我记得资料里写过：" + reference;
    }
    return "说到" + user + "，资料里是这么记的：" + reference;
}

std::string MockLlmEngine::generate(const std::string& prompt) {
    ++generateCount_;
    return composeReply(prompt);
}

void MockLlmEngine::generateStream(const std::string& prompt, TokenCallback callback,
                                   bool jsonMode) {
    ++generateCount_;
    streamChunkCount_ = 0;
    const bool previousJsonMode = jsonMode_;
    jsonMode_ = jsonMode_ || jsonMode;
    const std::string text = composeReply(prompt);
    jsonMode_ = previousJsonMode;
    if (text.empty() || !callback) {
        return;
    }

    const std::vector<std::string> chars = splitUtf8Chars(text);
    for (std::size_t i = 0; i < chars.size(); ++i) {
        if (streamDelay_.count() > 0) {
            std::this_thread::sleep_for(streamDelay_);
        }
        ++streamChunkCount_;
        callback(chars[i]);
    }
}

std::string MockLlmEngine::lastError() const {
    return lastError_;
}

const std::string& MockLlmEngine::lastPrompt() const {
    return lastPrompt_;
}

int MockLlmEngine::generateCount() const {
    return generateCount_;
}

int MockLlmEngine::streamChunkCount() const {
    return streamChunkCount_;
}

void MockLlmEngine::setReady(bool ready) {
    ready_ = ready;
    if (ready_) {
        lastError_.clear();
        return;
    }
    if (lastError_.empty()) {
        lastError_ = "模型未加载";
    }
}

void MockLlmEngine::setGenerateError(const std::string& error) {
    forcedError_ = error;
}

void MockLlmEngine::setStreamDelay(std::chrono::milliseconds delay) {
    streamDelay_ = delay;
}

void MockLlmEngine::enqueueReply(const std::string& text) {
    queuedReplies_.push_back(text);
}

void MockLlmEngine::clearQueuedReplies() {
    queuedReplies_.clear();
}

void MockLlmEngine::setJsonMode(bool enabled) {
    jsonMode_ = enabled;
}

std::string MockLlmEngine::wrapJson(const std::string& dialogue) const {
    std::string escaped;
    for (std::size_t i = 0; i < dialogue.size(); ++i) {
        const char c = dialogue[i];
        switch (c) {
            case '"': escaped += "\\\""; break;
            case '\\': escaped += "\\\\"; break;
            case '\n': escaped += "\\n"; break;
            case '\r': escaped += "\\r"; break;
            case '\t': escaped += "\\t"; break;
            default: escaped.push_back(c); break;
        }
    }
    return "{\"action\":\"点了点头\",\"dialogue\":\"" + escaped +
           "\",\"emotion\":\"平静\"}";
}

std::string MockLlmEngine::extractSection(const std::string& prompt, const std::string& marker) {
    const std::size_t start = prompt.find(marker);
    if (start == std::string::npos) {
        return std::string();
    }
    std::size_t lineStart = start + marker.size();
    if (lineStart < prompt.size() && prompt[lineStart] == '\n') {
        ++lineStart;
    }
    const std::size_t lineEnd = prompt.find('\n', lineStart);
    if (lineEnd == std::string::npos) {
        return prompt.substr(lineStart);
    }
    return prompt.substr(lineStart, lineEnd - lineStart);
}

std::string MockLlmEngine::extractFirstReference(const std::string& prompt) {
    const std::string marker = "【参考资料】";
    const std::size_t start = prompt.find(marker);
    if (start == std::string::npos) {
        return std::string();
    }
    std::size_t lineStart = prompt.find('\n', start);
    if (lineStart == std::string::npos) {
        return std::string();
    }
    ++lineStart;
    if (lineStart + 3 <= prompt.size() && prompt.compare(lineStart, 3, "1. ") == 0) {
        lineStart += 3;
    }
    const std::size_t lineEnd = prompt.find('\n', lineStart);
    if (lineEnd == std::string::npos) {
        return prompt.substr(lineStart);
    }
    return prompt.substr(lineStart, lineEnd - lineStart);
}

std::string MockLlmEngine::extractUserLine(const std::string& prompt) {
    const std::string marker = "<|im_start|>user\n";
    // The prompt can contain few-shot or history user turns; inspect the last one.
    const std::size_t start = prompt.rfind(marker);
    if (start == std::string::npos) {
        return std::string();
    }
    const std::size_t lineStart = start + marker.size();
    const std::size_t lineEnd = prompt.find('\n', lineStart);
    if (lineEnd == std::string::npos) {
        return prompt.substr(lineStart);
    }
    return prompt.substr(lineStart, lineEnd - lineStart);
}

std::vector<std::string> MockLlmEngine::splitUtf8Chars(const std::string& text) {
    std::vector<std::string> chars;
    std::size_t i = 0;
    while (i < text.size()) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        std::size_t len = 1;
        if ((c & 0x80) == 0) {
            len = 1;
        } else if ((c & 0xE0) == 0xC0) {
            len = 2;
        } else if ((c & 0xF0) == 0xE0) {
            len = 3;
        } else if ((c & 0xF8) == 0xF0) {
            len = 4;
        } else {
            ++i;
            continue;
        }
        if (i + len > text.size()) {
            break;
        }
        chars.push_back(text.substr(i, len));
        i += len;
    }
    return chars;
}
