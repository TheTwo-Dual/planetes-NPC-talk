#ifndef EDAI_MEMORY_BANK_H
#define EDAI_MEMORY_BANK_H

#include "MemoryFacts.h"
#include "RelationshipBook.h"
#include "SchemaVersions.h"
#include "Tokenizer.h"

#include <cstdint>
#include <fstream>
#include <functional>
#include <map>
#include <string>
#include <vector>

class MemoryBank {
public:
    static constexpr int kSchemaVersion = edai::schema::kMemoryBank;

    enum class Layer {
        Hot,
        Warm,
        Cold
    };

    struct MemoryEvent {
        std::string text;
        std::string speakerId;
        std::string appearanceID;
        std::string eventType = "dialogue";
        std::string location;
        std::string gameTime;
        double importance = 0.5;
    };

    struct ScheduleEntry {
        int dueTurn = 0;
        std::string text;
        std::string gameTime;
        std::string location;
        double importance = 0.5;
        bool fired = false;
    };

    struct Hit {
        std::string text;
        std::string role;
        int score;
        Layer layer;
        std::string layerLabel;
        double emotionalWeight;
        std::string appearanceID;
        std::string speakerId;
        std::string eventType;
        std::string location;
        std::string gameTime;
        double importance = 0.0;
        double keywordScore = 0.0;
        double semanticScore = 0.0;
        double hybridScore = 0.0;
        std::string matchReason;
    };

    struct ForgettingPolicy {
        std::size_t coldCapacity = kColdMax;
        double lowImportanceThreshold = 0.10;
        double importanceWeight = 0.65;
        double emotionalWeight = 0.20;
        double recencyWeight = 0.15;
    };

    struct ToolCall {
        bool found;
        std::string action;
        std::string query;
    };

    struct PromptInjection {
        std::string text;
        int tokens;
        bool hasHot;
        bool hasWarm;
        bool hasCold;
        bool mistakenIdentity;
    };

    struct InjectionBudget {
        int tokens = 0;
        bool includeCold = false;
        std::string appearanceID;
    };

    static constexpr std::size_t kMaxRecords = 100;
    static constexpr int kHotWindow = 10;
    static constexpr int kHighWeightBonus = 10;
    static constexpr std::size_t kWarmMax = 20;
    static constexpr std::size_t kColdMax = 100;
    static constexpr double kHighWeight = 0.8;
    static constexpr int kHotTokenBudget = 300;
    static constexpr int kWarmTokenBudget = 150;
    static constexpr int kColdTokenBudget = 50;
    static constexpr int kWarmHitMax = 3;
    static constexpr int kColdCharLimit = 15;
    static constexpr int kWarmSummaryCharLimit = 30;
    static constexpr int kAppearanceNearMax = 2;

    explicit MemoryBank(const std::string& role, const std::string& directory = ".");
    ~MemoryBank();

    MemoryBank(const MemoryBank&) = delete;
    MemoryBank& operator=(const MemoryBank&) = delete;

    bool load();
    bool flush();
    bool switchRole(const std::string& role);
    void setCurrentSpeaker(const std::string& speakerId);
    void setCurrentAppearance(const std::string& appearanceID);
    bool appendMemory(const std::string& content);
    bool appendMemory(const std::string& role, const std::string& content);
    bool appendMemory(const std::string& role, const std::string& content,
                      const std::string& emotion);
    bool appendMemory(const std::string& role, const std::string& content,
                      const std::string& emotion, const std::string& appearanceID);
    bool appendEvent(const MemoryEvent& event);

    // Structured facts live beside the episodic Hot/Warm/Cold transcript.
    bool addFact(const MemoryFacts::Fact& fact);
    bool markFactStatus(const std::string& subject, const std::string& predicate,
                        const std::string& object, const std::string& status);
    std::vector<MemoryFacts::Fact> searchFacts(const std::string& query, int topK = 4,
                                               bool activeOnly = true) const;
    std::string formatFacts(const std::string& query, int topK = 4,
                            int tokenBudget = 180) const;
    bool recordTurnFacts(const std::string& userInput,
                         const std::string& assistantReply,
                         const std::string& gameTime,
                         const std::string& location);

    RelationshipBook::Relation relation(const std::string& target) const;
    std::string formatRelations(const std::string& target,
                                int tokenBudget = 120) const;
    bool observePlayerTurn(const std::string& userInput);
    bool observeTurn(const std::string& target, const std::string& userInput);
    // Applies the NPC-side part of a relationship turn (for example a refusal).
    bool observeReply(const std::string& target, const std::string& assistantReply);
    bool recordScheduleEvent(const std::string& text, const std::string& gameTime,
                             const std::string& location, double importance = 0.5);
    bool recordOverheard(const std::string& speakerId, const std::string& text,
                         const std::string& topic, const std::string& gameTime,
                         const std::string& location, double confidence = 0.45);
    bool hearGossip(const MemoryFacts::Fact& fact, const std::string& from,
                    double decay = 0.75, int maxHops = 3);
    bool recordRelationshipEvent(const std::string& target,
                                  const std::string& action,
                                  const std::string& detail = std::string(),
                                  double importance = 0.6);
    bool addSchedule(int dueTurn, const std::string& text,
                     const std::string& gameTime, const std::string& location,
                     double importance = 0.5);
    std::vector<MemoryEvent> advanceSchedule(int turn, bool playerPresent);
    std::vector<ScheduleEntry> scheduleEntries() const;

    std::vector<Hit> search(const std::string& query, int topK = 3) const;
    std::vector<Hit> searchWarm(const std::string& query, int topK = 3) const;
    std::vector<Hit> searchCold(const std::string& query, int topK = 1) const;
    std::string formatHits(const std::vector<Hit>& hits) const;
    std::string formatHierarchy() const;
    std::string formatLayerDump(Layer layer) const;
    std::string formatColdRecall(const std::string& query) const;
    PromptInjection buildPromptInjection(const std::string& query, int nCtx,
                                         bool includeCold) const;
    PromptInjection buildPromptInjection(const std::string& query, int nCtx,
                                         bool includeCold,
                                         const std::string& currentAppearanceID) const;
    PromptInjection buildPromptInjection(const std::string& query,
                                         const InjectionBudget& budget) const;
    bool compress();
    void setForgettingPolicy(const ForgettingPolicy& policy);
    const ForgettingPolicy& forgettingPolicy() const;
    std::size_t forgottenCount() const;
    double coldImportance(std::size_t index) const;
    double coldRetentionScore(std::size_t index) const;
    void setEnableLlmSummary(bool enable);
    void setWarmSummarizer(std::function<std::string(const std::string&)> summarizer);
    void setColdSummarizer(std::function<std::string(const std::string&)> summarizer);
    bool enableLlmSummary() const;

    const std::string& role() const;
    const std::string& filePath() const;
    const std::string& currentSpeaker() const;
    const std::string& currentAppearance() const;
    std::size_t size() const;
    std::uint64_t revision() const;
    bool persistenceHealthy() const;
    std::size_t hotSize() const;
    std::size_t warmSize() const;
    std::size_t coldSize() const;
    void clear();
    std::string recordText(std::size_t index) const;
    std::string hotText(std::size_t index) const;
    std::string warmText(std::size_t index) const;
    std::string coldText(std::size_t index) const;
    std::string hotAppearance(std::size_t index) const;
    std::string coldAppearance(std::size_t index) const;
    double hotWeight(std::size_t index) const;
    int currentTurn() const;

    static ToolCall parseSearchMemory(const std::string& text);
    static std::string sanitizeRole(const std::string& role);
    // Speaker IDs may be Chinese names or "npc:xxx"; only file-breaking
    // characters are normalized, so NPC-to-NPC logs keep their identity.
    static std::string sanitizeSpeakerId(const std::string& id);
    // Stable ASCII role for a persona: display name, then config file stem,
    // then a short hash for non-ASCII names without a usable file stem.
    static std::string roleFromPersona(const std::string& displayName,
                                       const std::string& configPath);
    static std::string roleFileName(const std::string& role);
    static double weightFromEmotion(const std::string& emotion);
    static std::string layerLabel(Layer layer);
    static std::string certaintyPrefix(Layer layer);
    static int estimateTokens(const std::string& text);
    static int appearanceDistance(const std::string& left, const std::string& right);
    static bool appearancesNear(const std::string& left, const std::string& right);
    static std::string compressColdSnippet(const std::string& text);

private:
    struct Record {
        std::string text;
        std::map<std::string, int> termFreq;
    };

    struct LayerRecord {
        std::string text;
        double emotionalWeight;
        int bornTurn;
        std::string appearanceID;
        std::string speakerId;
        std::string eventType;
        std::string location;
        std::string gameTime;
        double importance;
        std::map<std::string, int> termFreq;
        std::vector<float> embedding;
    };

    std::string role_;
    std::string directory_;
    std::string filePath_;
    MemoryFacts facts_;
    RelationshipBook relationships_;
    std::string currentSpeaker_;
    std::string currentAppearance_;
    Tokenizer tokenizer_;
    mutable std::ofstream appendOut_;
    std::vector<Record> records_;
    std::map<std::string, std::vector<int> > invertedIndex_;
    std::vector<LayerRecord> hot_;
    std::vector<LayerRecord> warm_;
    std::vector<LayerRecord> cold_;
    std::vector<ScheduleEntry> schedule_;
    int currentTurn_;
    std::map<std::string, int> lastObservedTurns_;
    std::uint64_t revision_;
    bool persistenceHealthy_;
    bool enableLlmSummary_;
    ForgettingPolicy forgettingPolicy_;
    std::size_t forgottenCount_;
    std::function<std::string(const std::string&)> warmSummarizer_;
    std::function<std::string(const std::string&)> coldSummarizer_;

    void indexRecord(const std::string& text);
    void rebuildIndex();
    bool rewriteFile() const;
    bool writeImpression(int turn);
    bool loadSchedule();
    bool flushSchedule() const;
    std::string scheduleFilePath() const;
    bool openAppendStream();
    void closeAppendStream() const;
    bool persistNewRecord(const std::string& text, double weight,
                          const std::string& appearanceID, const std::string& speakerId,
                          const std::string& eventType = "dialogue",
                          const std::string& location = std::string(),
                          const std::string& gameTime = std::string(),
                          double importance = -1.0);
    void addToHot(const std::string& text, double weight, const std::string& appearanceID,
                  const std::string& speakerId,
                  const std::string& eventType = "dialogue",
                  const std::string& location = std::string(),
                  const std::string& gameTime = std::string(),
                  double importance = -1.0);
    bool compressLayers();
    bool rewriteLayerFiles() const;
    bool rewriteLayerFile(const std::string& path, const std::vector<LayerRecord>& records) const;
    bool loadLayerFile(const std::string& path, std::vector<LayerRecord>* records);
    void rebuildLayersFromRecords();
    void fillTermFreq(LayerRecord* record) const;
    std::vector<Hit> searchLayer(const std::vector<LayerRecord>& records,
                                 const std::string& query, int topK, Layer layer) const;
    std::vector<std::string> extractIndexTokens(const std::string& text) const;
    std::string layerFilePath(const char* suffix) const;
    bool isAllowedSpeaker(const std::string& role) const;
    static std::string trim(const std::string& text);
    static std::string sanitizeField(const std::string& text);
    static bool isSpeakerTag(const std::string& role);
    static bool isMeaningfulToken(const std::string& token);
    static int tokenWeight(const std::string& token);
    static std::string joinPath(const std::string& directory, const std::string& fileName);
    static std::string extractQuoted(const std::string& text, std::size_t from);
    static std::string truncateUtf8(const std::string& text, std::size_t maxChars);
    static std::string clampUtf8Chars(const std::string& text, std::size_t maxChars);
    static std::string summarizeWarm(const std::string& text);
    static std::string summarizeCold(const std::vector<LayerRecord>& records);
    std::string applyWarmSummary(const std::string& text) const;
    std::string applyColdSummary(const std::vector<LayerRecord>& records) const;
    static int retentionWindow(double weight);
    double retentionScore(const LayerRecord& record) const;
    static std::string speakerFromText(const std::string& text);
    static std::string joinPrefixed(const std::vector<std::string>& lines, Layer layer);
    static int parseLeadingInt(const std::string& text, bool* ok);
};

#endif
