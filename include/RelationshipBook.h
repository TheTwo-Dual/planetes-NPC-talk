#ifndef EDAI_RELATIONSHIP_BOOK_H
#define EDAI_RELATIONSHIP_BOOK_H

#include "SchemaVersions.h"

#include <cstddef>
#include <string>
#include <vector>

// Per-NPC relationship ledger. Affection is the player-facing coarse number;
// trust/debt/grudge are the NPC's internal, target-specific account.
class RelationshipBook {
public:
    static constexpr int kSchemaVersion = edai::schema::kRelationshipBook;

    struct Relation {
        std::string target;  // player / npc:<role>
        int trust = 0;       // -100..100
        int debt = 0;        // 人情债, 0..999
        int grudge = 0;      // 0..100
        int lastTurn = 0;
        std::string note;
    };

    RelationshipBook(std::string role, std::string directory = ".");

    bool load();
    bool flush();
    bool switchRole(const std::string& role, const std::string& directory);
    void clear();

    Relation get(const std::string& target) const;
    bool adjust(const std::string& target, int trustDelta, int debtDelta,
                int grudgeDelta, const std::string& note, int turn);
    bool applyTurn(const std::string& userInput, const std::string& assistantReply,
                   int turn);
    bool applyTurnFor(const std::string& target, const std::string& userInput,
                      const std::string& assistantReply, int turn);

    std::string formatForPrompt(const std::string& target,
                                int tokenBudget = 120) const;
    std::vector<Relation> all() const;
    std::size_t size() const;
    bool lastWriteFailed() const;
    const std::string& filePath() const;

private:
    std::string role_;
    std::string directory_;
    std::string filePath_;
    std::vector<Relation> relations_;
    bool lastWriteFailed_ = false;

    void rebuildFilePath();
    static std::string sanitizeField(const std::string& text);
    static std::string trim(const std::string& text);
    static bool containsAny(const std::string& text,
                            const std::vector<std::string>& needles);
    static int estimateTokens(const std::string& text);
};

#endif
