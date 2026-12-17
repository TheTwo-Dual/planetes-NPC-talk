#ifndef EDAI_DEBUG_COMMANDS_H
#define EDAI_DEBUG_COMMANDS_H

#include "FeatureFlags.h"
#include "GameContext.h"
#include "ILlmEngine.h"
#include "IntelligentCache.h"
#include "KnowledgeBase.h"
#include "Lorebook.h"
#include "MemoryBank.h"
#include "Persona.h"
#include "PromptBuilder.h"
#include "ResponseGenerator.h"

#include <string>
#include <vector>

class MockLlmEngine;

struct DebugContext {
    Persona* persona = nullptr;
    std::string* personaPath = nullptr;
    bool* personaLoaded = nullptr;
    std::string personaDir = "data/personas";
    std::string stateDir = "data/saves";
    Lorebook* lorebook = nullptr;
    MemoryBank* memoryBank = nullptr;
    std::string* memoryRole = nullptr;
    IntelligentCache* cache = nullptr;
    PromptBuilder* promptBuilder = nullptr;
    ResponseGenerator* generator = nullptr;
    GameContext* gameContext = nullptr;
    FeatureFlags* flags = nullptr;
    KnowledgeBase* knowledgeBase = nullptr;
    ILlmEngine* engine = nullptr;
    ILlmEngine* routerEngine = nullptr;
    MockLlmEngine* mockEngine = nullptr;
    std::string worldKnowledgeDir = "data/knowledge/world";
};

class DebugCommands {
public:
    explicit DebugCommands(const DebugContext& context);

    static bool isCommand(const std::string& line);
    std::string execute(const std::string& line);
    static std::string helpText();

private:
    DebugContext ctx_;

    std::string cmdHelp() const;
    std::string cmdPersonaList() const;
    std::string cmdPersonaSwitch(const std::string& name);
    std::string cmdPersonaCreate(const std::string& name, const std::string& personality);
    std::string cmdPersonaDelete(const std::string& name);
    std::string cmdPersonaShow(const std::string& name) const;
    std::string cmdPersonaEdit(const std::string& name, const std::string& field,
                              const std::string& value);
    std::string cmdLoreList() const;
    std::string cmdLoreQuery(const std::string& keyword) const;
    std::string cmdMemorySearch(const std::string& query) const;
    std::string cmdMemoryDump() const;
    std::string cmdMemoryLayer(MemoryBank::Layer layer) const;
    std::string cmdMemoryCompress();
    std::string cmdMemorySummaryTest(const std::string& text) const;
    std::string cmdMemoryClear();
    std::string cmdState() const;
    std::string cmdStateShow() const;
    std::string cmdStateWillingness() const;
    std::string cmdStateSetWillingness(int value);
    std::string cmdStateResetWillingness();
    std::string cmdStateSetAffection(int value);
    std::string cmdStateSetStatus(const std::string& value);
    std::string cmdGame() const;
    std::string cmdGameSet(const std::string& key, const std::string& value);
    std::string cmdGameClear();
    std::string cmdCacheClear();
    std::string cmdQueryRewrite(const std::string& text) const;
    std::string cmdEmote(const std::string& mode);
    std::string cmdJson(const std::string& mode);

    void bindPersona();
    std::string resolvePersonaPath(const std::string& name) const;
    static std::vector<std::string> tokenize(const std::string& line);
    static std::string trim(const std::string& text);
    static std::string joinPath(const std::string& directory, const std::string& fileName);
    static std::string fileStem(const std::string& fileName);
    static std::string sanitizeFileStem(const std::string& name);
    static std::vector<std::string> listTxtFiles(const std::string& directory);
    static bool ensureDirectory(const std::string& directory);
    static bool readPersonaName(const std::string& path, std::string* nameOut);
};

#endif
