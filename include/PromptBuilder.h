#ifndef EDAI_PROMPT_BUILDER_H
#define EDAI_PROMPT_BUILDER_H

#include "ContextTrace.h"
#include "DialogueMemory.h"
#include "Entity.h"
#include "FeatureFlags.h"
#include "GameContext.h"
#include "KnowledgeBase.h"
#include "LlmConfig.h"
#include "Lorebook.h"
#include "MemoryBank.h"
#include "Persona.h"
#include "UserProfile.h"

#include <cstddef>
#include <string>
#include <vector>

class PromptBuilder {
public:
    // 节点一修复 17.1：统一 token 预算分区。
    // 每模块预算由 nCtx 按比例推导，total = nCtx * 0.75（留 25% 安全余量）。
    struct Budget {
        int total = 0;
        int security = 0;
        int persona = 0;
        int gameContext = 0;
        int lorebook = 0;
        int knowledge = 0;
        int memory = 0;
        int window = 0;
        int input = 0;
        int generation = 0;
    };

    // 裁剪策略：先砍次要字段，再砍条目，最后截断。
    enum class TrimPolicy {
        KeepAll,     // 不裁剪
        DropFields,  // 按行丢弃末尾次要字段
        DropEntries, // 按行丢弃末尾条目
        Truncate     // 直接按 token 截断
    };

    static Budget computeBudget(int nCtx, int nPredict);
    // 统一 token 估算，复用 Tokenizer::tokenize(...).allTokens.size()。
    static int estimateTokens(const std::string& text);
    static void resetTokenEstimateCache();
    static std::size_t tokenEstimateCacheHits();
    static std::string fitToBudget(const std::string& text, int budgetTokens,
                                   TrimPolicy policy);

    explicit PromptBuilder(const LlmConfig& config = LlmConfig());

    std::string buildChatMl(const std::string& userInput,
                            const std::vector<KnowledgeBase::Hit>& hits) const;

    std::string buildChatMl(const std::string& userInput,
                            const std::vector<KnowledgeBase::Hit>& hits,
                            const UserProfile* profile,
                            const DialogueMemory* memory,
                            const std::string& emotion) const;

    std::string buildChatMl(const std::string& userInput,
                            const std::vector<KnowledgeBase::Hit>& hits,
                            const UserProfile* profile,
                            const DialogueMemory* memory,
                            const std::string& emotion,
                            const Persona* persona,
                            const Lorebook* lorebook) const;

    std::string buildChatMl(const std::string& userInput,
                            const std::vector<KnowledgeBase::Hit>& hits,
                            const UserProfile* profile,
                            const DialogueMemory* memory,
                            const std::string& emotion,
                            const Persona* persona,
                            const Lorebook* lorebook,
                            const std::string& recalledMemories,
                            const std::string& toolResults = std::string()) const;

    void setPersona(const Persona* persona);
    void setLorebook(const Lorebook* lorebook);
    void setMemoryBank(const MemoryBank* memoryBank);
    void setDialoguePartner(const Entity& partner);
    void setGameContext(const GameContext& gameContext);
    void setFlags(const FeatureFlags& flags);
    const Persona* persona() const;
    const Lorebook* lorebook() const;
    const MemoryBank* memoryBank() const;
    const Entity& dialoguePartner() const;
    const GameContext& gameContext() const;
    const FeatureFlags& flags() const;
    int lastMemoryTokens() const;
    // 最近一次拼装后的整段 Prompt token 估算，以及当前输入被裁剪后的 token 数。
    int lastPromptTokens() const;
    int lastInputTokens() const;
    int lastBudgetTotal() const;
    int lastTrimmedEntries() const;
    const edai::ContextTrace& lastContextTrace() const;

    std::string formatReferences(const std::vector<KnowledgeBase::Hit>& hits) const;
    const LlmConfig& config() const;

private:
    LlmConfig config_;
    const Persona* persona_;
    const Lorebook* lorebook_;
    const MemoryBank* memoryBank_;
    Entity partner_;
    GameContext gameContext_;
    FeatureFlags flags_;
    mutable int lastMemoryTokens_;
    mutable int lastPromptTokens_;
    mutable int lastInputTokens_;
    mutable int lastBudgetTotal_;
    mutable int lastTrimmedEntries_;
    mutable edai::ContextTrace lastContextTrace_;
    mutable bool warnedSmallCtx_;

    static int countNonEmptyLines(const std::string& text);

    std::string partnerPromptLine() const;
    std::string securityIdentityName() const;
    std::string securityHeader() const;
    std::string securityFooter() const;
    std::string emoteInstruction() const;
    std::string jsonOutputInstruction() const;
    std::string brevityInstruction() const;
    static std::string formatLifeMemories(const Persona* persona,
                                          const std::string& query,
                                          int maxItems, int tokenBudget);
    static void warnIfSmallContext(int nCtx, bool* warnedFlag);
    static std::size_t utf8Length(const std::string& text);
};

#endif
