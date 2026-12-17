#include "LlmConfig.h"

#include <cstdlib>
#include <string>

namespace {

bool envFlagTrue(const char* value) {
    if (value == nullptr) {
        return false;
    }
    const std::string text(value);
    return text == "1" || text == "true" || text == "TRUE" || text == "on" || text == "ON";
}

bool envFlagFalse(const char* value) {
    if (value == nullptr) {
        return false;
    }
    const std::string text(value);
    return text == "0" || text == "false" || text == "FALSE" || text == "off" || text == "OFF";
}

int envInt(const char* value, int fallback) {
    if (value == nullptr || value[0] == '\0') {
        return fallback;
    }
    try {
        return std::stoi(value);
    } catch (...) {
        return fallback;
    }
}

}

LlmConfig LlmConfig::fromEnvOrDefaults() {
    LlmConfig config;

    if (const char* path = std::getenv("EDAI_MODEL_PATH")) {
        if (path[0] != '\0') {
            config.modelPath = path;
        }
    }
    if (const char* router = std::getenv("EDAI_ROUTER_MODEL_PATH")) {
        if (router[0] != '\0') {
            config.routerModelPath = router;
        }
    }
    if (const char* enabled = std::getenv("EDAI_LLM_ENABLED")) {
        if (envFlagFalse(enabled)) {
            config.enabled = false;
        } else if (envFlagTrue(enabled)) {
            config.enabled = true;
        }
    }
    config.nCtx = envInt(std::getenv("EDAI_N_CTX"), config.nCtx);
    config.nPredict = envInt(std::getenv("EDAI_N_PREDICT"), config.nPredict);
    config.nThreads = envInt(std::getenv("EDAI_N_THREADS"), config.nThreads);
    config.nGpuLayers = envInt(std::getenv("EDAI_N_GPU_LAYERS"), config.nGpuLayers);
    if (const char* mode = std::getenv("EDAI_MEMORY_MODE")) {
        const std::string text(mode);
        if (text == "WINDOW_ONLY" || text == "window_only" || text == "0") {
            config.memoryMode = MemoryMode::WINDOW_ONLY;
        } else if (text == "WINDOW_WITH_SUMMARY" || text == "window_with_summary" ||
                   text == "1") {
            config.memoryMode = MemoryMode::WINDOW_WITH_SUMMARY;
        }
    }
    if (config.nPredict < 1) {
        config.nPredict = 256;
    }
    if (config.nCtx < 64) {
        config.nCtx = 2048;
    }
    if (config.nThreads < 1) {
        config.nThreads = 2;
    }
    return config;
}
