#ifndef EDAI_FEATURE_FLAGS_H
#define EDAI_FEATURE_FLAGS_H

#include <string>

struct FeatureFlags {
    bool enableSentiment = true;
    bool enableLorebook = true;
    bool enableMemoryBank = true;
    bool enableCache = true;
    bool enableStreaming = true;
    bool enableFunctionCall = true;
    bool enableSecurity = true;
    bool enableQueryRewrite = true;
    bool enableLlmSummary = true;
    bool enableEmote = true;
    bool enableJsonOutput = true;
    bool enableBrevityHint = false;

    static FeatureFlags fromEnv();
    std::string describe() const;
};

#endif
