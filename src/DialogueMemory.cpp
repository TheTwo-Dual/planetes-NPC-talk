#include "DialogueMemory.h"

#include "InputValidator.h"

#include <sstream>
#include <stdexcept>

DialogueMemory::DialogueMemory(std::size_t maxTurns, MemoryMode memoryMode)
    : maxTurns_(maxTurns),
      memoryMode_(memoryMode) {
    if (maxTurns_ == 0) {
        throw std::invalid_argument("DialogueMemory maxTurns must be at least 1");
    }
}

void DialogueMemory::addUser(const std::string& text) {
    add("user", text);
}

void DialogueMemory::addAssistant(const std::string& text) {
    add("assistant", text);
}

void DialogueMemory::addAssistant(const std::string& text,
                                  const std::string& summaryText) {
    add("assistant", text, summaryText);
}

void DialogueMemory::add(const std::string& role, const std::string& content) {
    add(role, content, std::string());
}

void DialogueMemory::add(const std::string& role, const std::string& content,
                         const std::string& summaryContent) {
    if (role != "user" && role != "assistant") {
        throw std::invalid_argument("DialogueMemory role must be user or assistant");
    }
    if (content.empty()) {
        return;
    }
    ChatMessage message;
    message.role = role;
    message.content = InputValidator::neutralizeChatMl(content);
    message.summaryContent = InputValidator::neutralizeChatMl(summaryContent);
    messages_.push_back(message);
    trimToWindow();
}

void DialogueMemory::clear() {
    messages_.clear();
    pendingEvicted_.clear();
    historicalSummaries_.clear();
}

void DialogueMemory::setMemoryMode(MemoryMode mode) {
    memoryMode_ = mode;
}

MemoryMode DialogueMemory::memoryMode() const {
    return memoryMode_;
}

std::vector<ChatMessage> DialogueMemory::recent() const {
    return std::vector<ChatMessage>(messages_.begin(), messages_.end());
}

std::string DialogueMemory::formatChatMl() const {
    std::ostringstream oss;
    for (std::deque<ChatMessage>::const_iterator it = messages_.begin();
         it != messages_.end(); ++it) {
        oss << "<|im_start|>" << it->role << "\n"
            << it->content << "\n"
            << "<|im_end|>\n";
    }
    return oss.str();
}

const std::vector<std::string>& DialogueMemory::historicalSummaries() const {
    return historicalSummaries_;
}

std::string DialogueMemory::formatHistoricalSummaries() const {
    if (historicalSummaries_.empty()) {
        return std::string();
    }
    std::ostringstream oss;
    oss << "【历史摘要】";
    for (std::size_t i = 0; i < historicalSummaries_.size(); ++i) {
        if (i > 0) {
            oss << "；";
        }
        oss << historicalSummaries_[i];
    }
    return oss.str();
}

std::size_t DialogueMemory::size() const {
    return messages_.size();
}

std::size_t DialogueMemory::maxTurns() const {
    return maxTurns_;
}

std::size_t DialogueMemory::maxMessages() const {
    return maxTurns_ * 2;
}

void DialogueMemory::trimToWindow() {
    const std::size_t limit = maxMessages();
    while (messages_.size() > limit) {
        onEvict(messages_.front());
        messages_.pop_front();
    }
    flushPendingSummary();
}

void DialogueMemory::onEvict(const ChatMessage& message) {
    if (memoryMode_ != MemoryMode::WINDOW_WITH_SUMMARY) {
        return;
    }
    pendingEvicted_.push_back(message);
}

void DialogueMemory::flushPendingSummary() {
    while (pendingEvicted_.size() >= 2) {
        std::vector<ChatMessage> batch;
        batch.push_back(pendingEvicted_[0]);
        batch.push_back(pendingEvicted_[1]);
        pendingEvicted_.erase(pendingEvicted_.begin(), pendingEvicted_.begin() + 2);
        const std::string summary = summarizeMessages(batch);
        if (summary.empty()) {
            continue;
        }
        historicalSummaries_.push_back(summary);
        while (historicalSummaries_.size() > kMaxSummaries) {
            historicalSummaries_.erase(historicalSummaries_.begin());
        }
    }
}

std::string DialogueMemory::summarizeMessages(const std::vector<ChatMessage>& batch) const {
    std::string userText;
    std::string assistantText;
    for (std::size_t i = 0; i < batch.size(); ++i) {
        const std::string& text = batch[i].summaryContent.empty()
                                      ? batch[i].content
                                      : batch[i].summaryContent;
        if (batch[i].role == "user" && userText.empty()) {
            userText = text;
        } else if (batch[i].role == "assistant" && assistantText.empty()) {
            assistantText = text;
        }
    }
    if (userText.empty() && !batch.empty()) {
        userText = batch.front().summaryContent.empty()
                       ? batch.front().content
                       : batch.front().summaryContent;
    }
    const std::string keywords = extractKeywords(userText);
    if (keywords.empty()) {
        return std::string();
    }
    std::string summary = "用户之前询问了" + keywords;
    const std::string answer = extractKeywords(assistantText);
    if (!answer.empty()) {
        summary += "，角色回应了" + answer;
    }
    return summary;
}

std::string DialogueMemory::extractKeywords(const std::string& text) {
    const std::vector<std::string> chars = splitUtf8Chars(text);
    std::string out;
    std::string prevCjk;
    std::string asciiWord;

    for (std::size_t i = 0; i < chars.size(); ++i) {
        const std::string& ch = chars[i];
        if (ch.empty()) {
            continue;
        }
        const unsigned char b0 = static_cast<unsigned char>(ch[0]);
        if (isAsciiWordChar(b0)) {
            asciiWord.push_back(static_cast<char>(b0));
            continue;
        }
        if (!asciiWord.empty()) {
            if (!out.empty()) {
                out += "、";
            }
            out += asciiWord;
            asciiWord.clear();
        }
        if (ch.size() == 1 && isAsciiSpace(b0)) {
            continue;
        }
        if (isPunctuation(ch)) {
            prevCjk.clear();
            continue;
        }
        if (isStopword(ch)) {
            continue;
        }
        if ((b0 & 0x80) == 0) {
            continue;
        }
        if (ch == prevCjk) {
            continue;
        }
        out += ch;
        prevCjk = ch;
    }
    if (!asciiWord.empty()) {
        if (!out.empty()) {
            out += "、";
        }
        out += asciiWord;
    }
    const std::vector<std::string> outChars = splitUtf8Chars(out);
    if (outChars.size() > 48) {
        out.clear();
        for (std::size_t i = 0; i < 48; ++i) {
            out += outChars[i];
        }
    }
    return out;
}

std::vector<std::string> DialogueMemory::splitUtf8Chars(const std::string& text) {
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

bool DialogueMemory::isAsciiSpace(unsigned char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

bool DialogueMemory::isPunctuation(const std::string& ch) {
    if (ch.empty()) {
        return false;
    }
    if (ch.size() == 1) {
        const unsigned char c = static_cast<unsigned char>(ch[0]);
        return c == ',' || c == '.' || c == '!' || c == '?' || c == ';' || c == ':' ||
               c == '"' || c == '\'' || c == '(' || c == ')' || c == '[' || c == ']' ||
               c == '{' || c == '}' || c == '-' || c == '/' || c == '\\';
    }
    return ch == "，" || ch == "。" || ch == "！" || ch == "？" || ch == "、" ||
           ch == "；" || ch == "：" || ch == "“" || ch == "”" || ch == "‘" ||
           ch == "’" || ch == "（" || ch == "）" || ch == "【" || ch == "】";
}

bool DialogueMemory::isStopword(const std::string& ch) {
    return ch == "的" || ch == "了" || ch == "是" || ch == "在" || ch == "我" ||
           ch == "你" || ch == "他" || ch == "她" || ch == "它" || ch == "吗" ||
           ch == "呢" || ch == "吧" || ch == "啊" || ch == "呀" || ch == "哦" ||
           ch == "嗯" || ch == "不" || ch == "没" || ch == "有" || ch == "和" ||
           ch == "就" || ch == "都" || ch == "也" || ch == "还" || ch == "这" ||
           ch == "那" || ch == "么" || ch == "怎" || ch == "样" || ch == "什" ||
           ch == "着" || ch == "过" || ch == "给" || ch == "对" || ch == "把" ||
           ch == "让" || ch == "被" || ch == "从" || ch == "到" || ch == "与" ||
           ch == "及" || ch == "或" || ch == "但" || ch == "如" || ch == "以" ||
           ch == "可" || ch == "会" || ch == "能" || ch == "一" || ch == "下";
}

bool DialogueMemory::isAsciiWordChar(unsigned char c) {
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}
