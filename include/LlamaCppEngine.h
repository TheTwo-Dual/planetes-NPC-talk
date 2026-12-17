#ifndef EDAI_LLAMA_CPP_ENGINE_H
#define EDAI_LLAMA_CPP_ENGINE_H

#include "ILlmEngine.h"
#include "LlmConfig.h"

#include <string>
#include <vector>

class LlamaCppEngine : public ILlmEngine {
public:
    explicit LlamaCppEngine(const LlmConfig& config);
    ~LlamaCppEngine() override;

    LlamaCppEngine(const LlamaCppEngine&) = delete;
    LlamaCppEngine& operator=(const LlamaCppEngine&) = delete;

    bool isReady() const override;
    std::string generate(const std::string& prompt) override;
    void generateStream(const std::string& prompt, TokenCallback callback) override;
    std::string lastError() const override;
    static int commonPrefixLength(const std::vector<int>& a, const std::vector<int>& b);

private:
    LlmConfig config_;
    bool ready_;
    std::string lastError_;
    void* model_;
    void* ctx_;
    void* sampler_;
    std::vector<int> cachedPromptTokens_;

    void load();
    void unload();
};

#endif
