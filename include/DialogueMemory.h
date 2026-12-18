#ifndef EDAI_DIALOGUE_MEMORY_H
#define EDAI_DIALOGUE_MEMORY_H

#include "LlmConfig.h"

#include <cstddef>
#include <deque>
#include <string>
#include <vector>

struct ChatMessage {
    std::string role;
    std::string content;
    // Plain-text form used by summaries; content may be canonical JSON.
    std::string summaryContent;
};

class DialogueMemory {
public:
    explicit DialogueMemory(std::size_t maxTurns = 2,
                            MemoryMode memoryMode = MemoryMode::WINDOW_WITH_SUMMARY);

    void addUser(const std::string& text);
    void addAssistant(const std::string& text);
    void addAssistant(const std::string& text, const std::string& summaryText);
    void add(const std::string& role, const std::string& content);
    void add(const std::string& role, const std::string& content,
             const std::string& summaryContent);
    void clear();

    void setMemoryMode(MemoryMode mode);
    MemoryMode memoryMode() const;

    std::vector<ChatMessage> recent() const;
    std::string formatChatMl() const;
    const std::vector<std::string>& historicalSummaries() const;
    std::string formatHistoricalSummaries() const;

    std::size_t size() const;
    std::size_t maxTurns() const;
    std::size_t maxMessages() const;

private:
    static const std::size_t kMaxSummaries = 8;

    std::size_t maxTurns_;
    MemoryMode memoryMode_;
    std::deque<ChatMessage> messages_;
    std::vector<ChatMessage> pendingEvicted_;
    std::vector<std::string> historicalSummaries_;

    void trimToWindow();
    void onEvict(const ChatMessage& message);
    void flushPendingSummary();
    std::string summarizeMessages(const std::vector<ChatMessage>& batch) const;
    static std::string extractKeywords(const std::string& text);
    static std::vector<std::string> splitUtf8Chars(const std::string& text);
    static bool isAsciiSpace(unsigned char c);
    static bool isPunctuation(const std::string& ch);
    static bool isStopword(const std::string& ch);
    static bool isAsciiWordChar(unsigned char c);
};

#endif
