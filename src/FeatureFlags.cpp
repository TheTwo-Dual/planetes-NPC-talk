#include "FeatureFlags.h"

#include <cstdlib>
#include <sstream>

namespace {

bool envDisabled(const char* name) {
    const char* value = std::getenv(name);
    if (value == nullptr || value[0] == '\0') {
        return false;
    }
    const std::string text(value);
    return text == "1" || text == "true" || text == "TRUE" || text == "on" ||
           text == "ON" || text == "yes" || text == "YES";
}

const char* onOff(bool enabled) {
    return enabled ? "on" : "off";
}

}

FeatureFlags FeatureFlags::fromEnv() {
    FeatureFlags flags;
    if (envDisabled("EDAI_DISABLE_SENTIMENT")) {
        flags.enableSentiment = false;
    }
    if (envDisabled("EDAI_DISABLE_LOREBOOK")) {
        flags.enableLorebook = false;
    }
    if (envDisabled("EDAI_DISABLE_MEMORY_BANK")) {
        flags.enableMemoryBank = false;
    }
    if (envDisabled("EDAI_DISABLE_CACHE")) {
        flags.enableCache = false;
    }
    if (envDisabled("EDAI_DISABLE_STREAMING")) {
        flags.enableStreaming = false;
    }
    if (envDisabled("EDAI_DISABLE_FUNCTION_CALL")) {
        flags.enableFunctionCall = false;
    }
    if (envDisabled("EDAI_DISABLE_SECURITY")) {
        flags.enableSecurity = false;
    }
    if (envDisabled("EDAI_DISABLE_QUERY_REWRITE")) {
        flags.enableQueryRewrite = false;
    }
    if (envDisabled("EDAI_DISABLE_LLM_SUMMARY")) {
        flags.enableLlmSummary = false;
    }
    if (envDisabled("EDAI_DISABLE_EMOTE")) {
        flags.enableEmote = false;
    }
    if (envDisabled("EDAI_DISABLE_JSON_OUTPUT")) {
        flags.enableJsonOutput = false;
    }
    if (envDisabled("EDAI_ENABLE_BREVITY_HINT")) {
        flags.enableBrevityHint = true;
    }
    return flags;
}

std::string FeatureFlags::describe() const {
    std::ostringstream oss;
    oss << "sentiment=" << onOff(enableSentiment)
        << " lorebook=" << onOff(enableLorebook)
        << " memory=" << onOff(enableMemoryBank)
        << " cache=" << onOff(enableCache)
        << " streaming=" << onOff(enableStreaming)
        << " function_call=" << onOff(enableFunctionCall)
        << " security=" << onOff(enableSecurity)
        << " query_rewrite=" << onOff(enableQueryRewrite)
        << " llm_summary=" << onOff(enableLlmSummary)
        << " emote=" << onOff(enableEmote)
        << " json=" << onOff(enableJsonOutput)
        << " brevity=" << onOff(enableBrevityHint);
    return oss.str();
}
