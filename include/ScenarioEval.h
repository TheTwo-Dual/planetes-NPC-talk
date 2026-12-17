#ifndef EDAI_SCENARIO_EVAL_H
#define EDAI_SCENARIO_EVAL_H

#include "ILlmEngine.h"

#include <string>
#include <utility>
#include <vector>

struct ScenarioTurn {
    std::string user;
    std::string mockReply;
    bool expectJson = true;
    std::vector<std::string> expectContains;
    std::vector<std::string> expectNotContains;
    std::vector<std::string> expectPromptContains;
};

struct Scenario {
    std::string name;
    std::string personaPath;
    std::vector<std::pair<std::string, std::string>> seedMemory;
    std::vector<ScenarioTurn> turns;
};

struct ScenarioFailure {
    int turn = 0;
    std::string check;
    std::string detail;
};

struct ScenarioResult {
    std::string name;
    int turns = 0;
    int checks = 0;
    int passed = 0;
    std::vector<ScenarioFailure> failures;

    bool ok() const { return checks > 0 && passed == checks; }
};

class ScenarioEval {
public:
    static bool load(const std::string& path, Scenario* scenario, std::string* error);
    static ScenarioResult run(const Scenario& scenario, ILlmEngine* engine,
                              const std::string& workDir);
};

#endif
