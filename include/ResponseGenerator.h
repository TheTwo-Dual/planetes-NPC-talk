#ifndef EDAI_RESPONSE_GENERATOR_H
#define EDAI_RESPONSE_GENERATOR_H

#include "FeatureFlags.h"
#include "GameContext.h"
#include "ILlmEngine.h"
#include "InputValidator.h"
#include "IntelligentCache.h"
#include "KnowledgeBase.h"
#include "MemoryBank.h"
#include "Persona.h"
#include "PromptBuilder.h"
#include "Tokenizer.h"

#include <functional>
#include <iosfwd>
#include <random>
#include <string>
#include <vector>

class ResponseGenerator {
public:
    enum class GenerateMode {
        Template,
        Llm,
        FallbackTemplate,
        Cache,
        TalkRefused,
        SecurityBlocked
    };

    // Fixed pipeline shared by every dialogue turn. The order is enforced by
    // generateWithContext() and must not be reordered by the model.
    struct PipelineStep {
        enum Stage {
            InputValidation = 1,
            CacheCheck,
            JailbreakCheck,
            LoadPersona,
            KnowledgeRetrieval,
            MemoryRetrieval,
            PromptAssembly,
            LlmGeneration,
            ToolInterception,
            MemoryWriteback
        };
    };

    struct GenerateResult {
        std::string text;
        GenerateMode mode;
        std::string prompt;
        std::string rawModelText;
        std::string fallbackReason;
        bool usedMemoryTool;
        std::string toolQuery;
        std::string recalledMemories;
        bool usedActionTool;
        std::string actionItem;
        bool usedQuestTool;
        std::string questName;
        bool refusedTalk;
        bool securityBlocked;
        std::string emoteAction;
        std::string emoteDialogue;
        std::string displayText;
        bool jsonParsed;
        std::string jsonError;
        std::string canonicalJson;
        std::string npcEmotion;
        bool persistenceDegraded = false;
        std::string persistenceError;
    };

    struct EmoteParts {
        std::string action;
        std::string dialogue;
        std::string display;
    };

    ResponseGenerator();
    explicit ResponseGenerator(unsigned int seed);
    ResponseGenerator(unsigned int seed, ILlmEngine* engine, const PromptBuilder& promptBuilder);

    std::string generate(const std::string& userInput, const std::string& knowledge) const;
    GenerateResult generateWithContext(const std::string& userInput,
                                       const std::vector<KnowledgeBase::Hit>& hits) const;
    GenerateResult generateWithContext(const std::string& userInput,
                                       const std::vector<KnowledgeBase::Hit>& hits,
                                       const UserProfile* profile,
                                       const DialogueMemory* memory,
                                       const std::string& emotion) const;
    GenerateResult generateWithContext(const std::string& userInput,
                                       const std::vector<KnowledgeBase::Hit>& hits,
                                       const UserProfile* profile,
                                       const DialogueMemory* memory,
                                       const std::string& emotion,
                                       ILlmEngine::TokenCallback onToken) const;
    std::string extractTopic(const std::string& userInput) const;

    const std::vector<std::string>& knowledgeTemplates() const;
    const std::vector<std::string>& defaultReplies() const;

    void setEngine(ILlmEngine* engine);
    void setIntentEngine(ILlmEngine* engine);
    ILlmEngine* intentEngine() const;
    void setCache(IntelligentCache* cache);
    void setMemoryBank(MemoryBank* memoryBank);
    void setPromptBuilder(const PromptBuilder& promptBuilder);
    void setGameContext(const GameContext& gameContext);
    void setGameContextTarget(GameContext* gameContext);
    const GameContext& gameContext() const;
    void setValidator(const InputValidator* validator);
    // True when the configured hard security filter would reject this input.
    // The REPL uses it to avoid persisting blocked input into long-term memory.
    bool wouldBlockInput(const std::string& userInput) const;
    void setPersona(Persona* persona);
    void setWarningStream(std::ostream* stream);
    // Optional stream that records the fixed 10-step pipeline order.
    void setPipelineStream(std::ostream* stream);
    // When enabled, the reply is written back to the MemoryBank at step 10.
    void setAutoMemoryWriteback(bool enabled);
    void setFlags(const FeatureFlags& flags);
    const FeatureFlags& flags() const;
    const edai::ContextTrace& lastContextTrace() const;

    static const char* pipelineStepLabel(int stage);
    static EmoteParts parseEmote(const std::string& text);

private:
    mutable std::mt19937 rng_;
    Tokenizer tokenizer_;
    std::vector<std::string> knowledgeTemplates_;
    std::vector<std::string> defaultReplies_;
    ILlmEngine* engine_;
    ILlmEngine* intentEngine_;
    IntelligentCache* cache_;
    MemoryBank* memoryBank_;
    mutable PromptBuilder promptBuilder_;
    const InputValidator* validator_;
    Persona* persona_;
    std::ostream* warningStream_;
    std::ostream* pipelineStream_;
    GameContext* gameContextTarget_;
    bool autoMemoryWriteback_;
    FeatureFlags flags_;

    std::string runEngine(const std::string& prompt,
                          ILlmEngine::TokenCallback onToken,
                          bool jsonMode) const;
    std::string postProcess(const std::string& text) const;
    bool applyJsonReply(const std::string& raw, GenerateResult* result) const;
    std::string cacheKeyFor(const std::string& userInput,
                            const std::vector<KnowledgeBase::Hit>& hits,
                            const DialogueMemory* memory) const;
    void emitStream(const std::string& text,
                    ILlmEngine::TokenCallback onToken) const;
    ILlmEngine* resolveIntentEngine() const;
    void emitPipelineStep(int stage) const;
    void emitMemoryWriteback(GenerateResult& result,
                             const std::string& emotion,
                             const std::string& userInput) const;

    void initTemplates();
    std::string pick(const std::vector<std::string>& items) const;
    static std::string replaceAll(std::string text, const std::string& from, const std::string& to);
    static std::string sanitizeTemplateText(const std::string& text);
    void warnFallback(const std::string& reason) const;
    void applyNaturalEnd(const std::string& replyText) const;
    static bool containsNaturalEndPhrase(const std::string& text);
    void applyEmote(GenerateResult* result) const;
    static std::string trimCopy(const std::string& text);
    static std::string formatEmoteDisplay(const std::string& action,
                                          const std::string& dialogue);
};

#endif
