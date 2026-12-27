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
    std::string generateAuxiliary(const std::string& prompt) override;
    void generateStream(const std::string& prompt, TokenCallback callback,
                        bool jsonMode = false) override;
    std::string lastError() const override;
    void setJsonMode(bool enabled) override;
    static int commonPrefixLength(const std::vector<int>& a, const std::vector<int>& b);

private:
    LlmConfig config_;
    bool ready_;
    std::string lastError_;
    void* model_;
    void* ctx_;
    // Separate KV context for short auxiliary prompts (intent classification).
    // It shares model weights but not the main prompt cache.
    void* auxCtx_;
    int auxCtxSize_;
    void* sampler_;
    void* jsonSampler_;
    bool jsonMode_;
    std::vector<int> cachedPromptTokens_;
    std::vector<int> auxCachedPromptTokens_;

    void load();
    void unload();
    void rebuildSampler();
    void generateStreamImpl(void* context, int nCtx, int nPredict,
                            const char* label, std::vector<int>* cachedTokens,
                            const std::string& prompt, TokenCallback callback,
                            bool jsonMode);
};

#endif
