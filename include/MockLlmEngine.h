#ifndef EDAI_MOCK_LLM_ENGINE_H
#define EDAI_MOCK_LLM_ENGINE_H

#include "ILlmEngine.h"

#include <chrono>
#include <string>
#include <vector>

class MockLlmEngine : public ILlmEngine {
public:
    bool isReady() const override;
    std::string generate(const std::string& prompt) override;
    void generateStream(const std::string& prompt, TokenCallback callback,
                        bool jsonMode = false) override;
    std::string lastError() const override;

    const std::string& lastPrompt() const;
    int generateCount() const;
    int streamChunkCount() const;
    void setReady(bool ready);
    void setGenerateError(const std::string& error);
    void setStreamDelay(std::chrono::milliseconds delay);
    void enqueueReply(const std::string& text);
    void clearQueuedReplies();
    void setJsonMode(bool enabled) override;

private:
    bool ready_ = true;
    bool jsonMode_ = false;
    int generateCount_ = 0;
    int streamChunkCount_ = 0;
    std::chrono::milliseconds streamDelay_{8};
    std::string lastPrompt_;
    std::string lastError_;
    std::string forcedError_;
    std::vector<std::string> queuedReplies_;

    std::string composeReply(const std::string& prompt);
    std::string composePlainReply(const std::string& prompt);
    std::string wrapJson(const std::string& dialogue) const;
    static std::string extractFirstReference(const std::string& prompt);
    static std::string extractUserLine(const std::string& prompt);
    static std::string extractSection(const std::string& prompt, const std::string& marker);
    static std::vector<std::string> splitUtf8Chars(const std::string& text);
};

#endif
