#ifndef EDAI_SCENARIO_EVAL_H
#define EDAI_SCENARIO_EVAL_H

#include "ContextTrace.h"
#include "ILlmEngine.h"

#include <string>
#include <utility>
#include <vector>

struct ScenarioTurn {
    std::string user;
    std::string intentReply;
    std::vector<std::string> mockReplies;
    bool expectJson = true;
    std::vector<std::string> expectContains;
    std::vector<std::string> expectNotContains;
    std::vector<std::string> expectPromptContains;
    std::vector<std::string> expectFact;
    std::vector<std::string> expectNoFact;
    std::vector<std::string> expectFactStatus;
    int expectActionTool = -1;
    std::string expectActionItem;
    int expectQuestTool = -1;
    std::string expectQuestName;
    int expectMemoryTool = -1;
    std::string expectToolQuery;
    int expectAffection = -1;
    int expectTrust = -999;
    int expectRelationDebt = -999;
    int expectGrudge = -999;
};

struct Scenario {
    std::string name;
    std::string personaPath;
    bool enableTools = false;
    int affection = -1;
    std::string gameTime;
    std::string location;
    std::vector<std::pair<std::string, std::string>> seedMemory;
    std::vector<ScenarioTurn> turns;
};

struct ScenarioFailure {
    int turn = 0;
    std::string check;
    std::string detail;
};

struct ScenarioTurnResult {
    int turn = 0;
    std::string user;
    std::string prompt;
    edai::ContextTrace contextTrace;
    std::string raw;
    std::string visible;
    bool jsonParsed = false;
    std::string jsonError;
    bool usedActionTool = false;
    std::string actionItem;
    bool usedQuestTool = false;
    std::string questName;
    bool usedMemoryTool = false;
    std::string toolQuery;
    std::vector<std::string> facts;
    int affection = 0;
    int trust = 0;
    int relationDebt = 0;
    int grudge = 0;
};

struct ScenarioResult {
    std::string name;
    int turns = 0;
    int checks = 0;
    int passed = 0;
    std::vector<ScenarioFailure> failures;
    std::vector<ScenarioTurnResult> turnResults;

    bool ok() const { return checks > 0 && passed == checks; }
};

class ScenarioEval {
public:
    static bool load(const std::string& path, Scenario* scenario, std::string* error);
    static ScenarioResult run(const Scenario& scenario, ILlmEngine* engine,
                              const std::string& workDir);
};

#endif
