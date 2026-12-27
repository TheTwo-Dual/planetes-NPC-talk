#ifndef EDAI_ILLM_ENGINE_H
#define EDAI_ILLM_ENGINE_H

#include <functional>
#include <string>

class ILlmEngine {
public:
    using TokenCallback = std::function<void(const std::string&)>;

    virtual ~ILlmEngine() = default;
    virtual bool isReady() const = 0;
    virtual std::string generate(const std::string& prompt) = 0;
    // Short, non-player-facing prompts (intent classification, query rewrite)
    // use a separate KV context when the backend supports it.
    virtual std::string generateAuxiliary(const std::string& prompt) {
        return generate(prompt);
    }
    virtual void generateStream(const std::string& prompt, TokenCallback callback,
                                bool jsonMode = false) = 0;
    virtual std::string lastError() const = 0;
    virtual void setJsonMode(bool enabled) { (void)enabled; }
};

#endif
