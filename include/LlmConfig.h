#ifndef EDAI_LLM_CONFIG_H
#define EDAI_LLM_CONFIG_H

#include <string>

enum class MemoryMode {
    WINDOW_ONLY,
    WINDOW_WITH_SUMMARY
};

struct LlmConfig {
    bool enabled = true;
    std::string modelPath = "models/Qwen2.5-0.5B-Instruct-Q4_K_M.gguf";
    std::string routerModelPath;
    // 17.6：Tifa 类 RP 默认 nCtx=8192 / nPredict=512（原 17.1 为 2048/256）。
    // 非法值回退仍用 2048/256，见 fromEnvOrDefaults 与 PromptBuilder::computeBudget。
    int nCtx = 8192;
    int nPredict = 512;
    int nThreads = 2;
    int nGpuLayers = 0;
    float temperature = 0.7f;
    float topP = 0.9f;
    bool useMmap = true;
    MemoryMode memoryMode = MemoryMode::WINDOW_WITH_SUMMARY;
    std::string systemPrompt =
        "你是一个游戏里的智能NPC助手。请用自然、口语化的中文和当前对话对象说话。"
        "回答必须依据下面的「参考资料」；资料不够就直说不知道，不要编造设定或剧情。"
        "每次只回答当前对话对象这一句，不要自我介绍，不要列条目。";

    static LlmConfig fromEnvOrDefaults();
};

#endif
