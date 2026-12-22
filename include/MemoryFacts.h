#ifndef EDAI_MEMORY_FACTS_H
#define EDAI_MEMORY_FACTS_H

#include "SchemaVersions.h"

#include <cstddef>
#include <string>
#include <vector>

// Structured, per-NPC facts. This is deliberately separate from MemoryBank's
// episodic transcript: facts have a subject/predicate/object key so they can be
// updated, superseded, and retrieved without re-reading a whole conversation.
class MemoryFacts {
public:
    static constexpr int kSchemaVersion = edai::schema::kMemoryFacts;

    struct Fact {
        std::string subject;    // player / npc:<role> / village
        std::string predicate;  // identity / promise / debt / item / stored_item / quest / knowledge / relation
        std::string object;
        std::string text;       // one short line for prompt injection
        std::string source = "heard";  // witnessed / heard / rumor / inferred
        std::string status = "active"; // active / done / declined / superseded
        std::string gameTime;
        std::string location;
        double confidence = 0.9;
        double importance = 0.5;
        int turn = 0;
        std::string origin;     // first speaker/source of a rumor
        std::string heardFrom;  // who told this NPC
        int hops = 0;           // 0 = direct, 1 = overheard, >1 = retold
    };

    static constexpr std::size_t kMaxFacts = 256;

    MemoryFacts(std::string role, std::string directory = ".");

    bool load();
    bool flush();
    bool switchRole(const std::string& role, const std::string& directory);
    bool addOrUpdate(const Fact& fact);
    bool markStatus(const std::string& subject, const std::string& predicate,
                    const std::string& object, const std::string& status);

    std::vector<Fact> search(const std::string& query, int topK = 4,
                             bool activeOnly = true) const;
    std::string formatForPrompt(const std::string& query, int topK = 4,
                                int tokenBudget = 180) const;

    std::size_t size() const;
    bool containsKey(const std::string& key) const;
    bool lastWriteFailed() const;
    void clear();
    const std::string& role() const;
    const std::string& filePath() const;

    // Rule-based extraction for the MVP. A later phase can replace this with a
    // model-backed extractor without changing the Fact schema.
    static bool extractFromTurn(const std::string& userInput,
                                const std::string& assistantReply,
                                const std::string& gameTime,
                                const std::string& location,
                                int turn,
                                std::vector<Fact>* facts);
    static std::string sourceLabel(const std::string& source);
    static std::string keyOf(const Fact& fact);
    static std::string stripAttribution(const std::string& text);

private:
    std::string role_;
    std::string directory_;
    std::string filePath_;
    std::vector<Fact> facts_;
    bool lastWriteFailed_ = false;

    void rebuildFilePath();
    static std::string sanitizeField(const std::string& text);
    static std::string trim(const std::string& text);
    static bool containsAny(const std::string& text,
                            const std::vector<std::string>& needles);
    static std::string extractAfter(const std::string& text,
                                    const std::string& marker,
                                    std::size_t maxChars = 24);
    static std::string extractBefore(const std::string& text,
                                     const std::string& marker,
                                     std::size_t maxChars = 8);
    static std::string stripObjectPrefixes(const std::string& text);
    static std::string stripObjectSuffixes(const std::string& text);
    static bool isTemporalObject(const std::string& text);
    static int estimateTokens(const std::string& text);
};

#endif
