#ifndef EDAI_PERSONA_H
#define EDAI_PERSONA_H

#include "GameContext.h"
#include "SchemaVersions.h"

#include <string>
#include <vector>

class Persona {
public:
    static constexpr int kSchemaVersion = edai::schema::kPersona;

    static const char* talkRefusedReply();
    static std::string talkRefusedReply(const std::string& name);

    Persona();

    bool loadPersona(const std::string& configPath);
    bool save(const std::string& configPath) const;
    // Runtime state (affection / state / willingness / mood) lives outside the
    // static persona config so a normal conversation never rewrites data files.
    bool loadState(const std::string& statePath);
    bool saveState(const std::string& statePath) const;
    bool setField(const std::string& field, const std::string& value);

    void setName(const std::string& name);
    void setPersonality(const std::string& personality);
    void setKnowledgePath(const std::string& path);
    void setKnowledgeDir(const std::string& path);
    void setAffection(int value);
    void setCurrentState(const std::string& state);
    void setTalkWillingness(int value);
    void setAppearanceID(const std::string& appearanceID);
    void addAffection(int delta);
    void applyUserInput(const std::string& userInput);
    void applyGameContext(const GameContext& gameContext);
    void applyTalkTurn(const std::string& emotion);

    const std::string& name() const;
    const std::string& personality() const;
    const std::string& knowledgePath() const;
    const std::string& knowledgeDir() const;
    const std::string& configPath() const;
    int affection() const;
    int initialAffection() const;
    int talkWillingness() const;
    const std::string& currentState() const;

    const std::string& getAge() const;
    const std::string& getGender() const;
    const std::string& getOccupation() const;
    const std::string& getSpeechStyle() const;
    const std::string& getCatchphrase() const;
    const std::string& getBackground() const;
    const std::string& getGoal() const;
    const std::string& getFear() const;
    const std::string& getTabooTopics() const;
    const std::string& getRelationships() const;
    const std::string& getMood() const;
    const std::string& getIntellect() const;
    const std::string& getKnowledgeScope() const;
    const std::string& getAttitude() const;
    const std::string& appearanceID() const;
    const std::vector<std::string>& lifeMemories() const;

    std::string systemPrompt() const;
    std::string stateSnippet() const;
    std::string willingnessSnippet() const;
    // Stable identity fields and per-turn state are split so the stable part
    // can sit at the front of the prompt and reuse the KV prefix.
    std::string formatStablePrompt() const;
    std::string formatStatePrompt() const;
    std::string autoEndHint() const;
    std::string formatSelfAwareness() const;
    std::string formatStructuredPrompt() const;
    std::string formatFields() const;
    std::string formatSelfAwarenessFields() const;
    bool loaded() const;
    bool refusesTalk() const;

private:
    std::string name_;
    std::string age_;
    std::string gender_;
    std::string occupation_;
    std::string personality_;
    std::string speechStyle_;
    std::string catchphrase_;
    std::string background_;
    std::string goal_;
    std::string fear_;
    std::string tabooTopics_;
    std::string relationships_;
    std::vector<std::string> lifeMemories_;
    std::string mood_;
    std::string intellect_;
    std::string knowledgeScope_;
    std::string attitude_;
    std::string appearanceID_;
    std::string knowledgePath_;
    std::string knowledgeDir_;
    std::string configPath_;
    std::string currentState_;
    int affection_;
    int initialAffection_;
    int talkWillingness_;
    bool loaded_;
    bool explicitAffection_;

    void resetFields();
    bool applyKeyValue(const std::string& key, const std::string& value, bool fromFile);

    static std::string trim(const std::string& text);
    static std::string normalizeKey(const std::string& key);
    static std::string defaultSystemPrompt();
    static int clampAffection(int value);
    static int clampWillingness(int value);
    static bool parseInt(const std::string& text, int* out);
    static bool isBattleOrRestState(const std::string& state);
};

#endif
