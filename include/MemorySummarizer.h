#ifndef EDAI_MEMORY_SUMMARIZER_H
#define EDAI_MEMORY_SUMMARIZER_H

#include "ILlmEngine.h"

#include <cstddef>
#include <string>

class MemorySummarizer {
public:
    static const int kWarmCharLimit = 30;
    static const int kColdCharLimit = 15;

    MemorySummarizer();
    explicit MemorySummarizer(ILlmEngine* engine);

    void setEngine(ILlmEngine* engine);
    ILlmEngine* engine() const;

    static std::string buildWarmPrompt(const std::string& text);
    static std::string buildColdPrompt(const std::string& text);
    static std::string parseSummary(const std::string& text, std::size_t maxChars);
    static std::string clampUtf8(const std::string& text, std::size_t maxChars);
    static bool isPolluted(const std::string& summary, std::size_t maxChars);

    std::string summarizeWarm(const std::string& text) const;
    std::string summarizeCold(const std::string& text) const;

private:
    ILlmEngine* engine_;

    std::string summarize(const std::string& text, const std::string& prompt,
                          std::size_t maxChars, const char* kind) const;
    static std::string trim(const std::string& text);
    static std::string firstLine(const std::string& text);
};

#endif
