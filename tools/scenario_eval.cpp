#include "IntentClassifier.h"
#include "LlamaCppEngine.h"
#include "LlmConfig.h"
#include "MockLlmEngine.h"
#include "ScenarioEval.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

namespace {

void printUsage() {
    std::cout
        << "Usage: scenario_eval [--scenario <file> | --scenario-dir <dir>] ...\n"
        << "                     [--mock | --model <gguf>] [--workdir <dir>]\n"
        << "                     [--json-report <file>] [--sft-jsonl <file>]\n";
}

std::string jsonEscape(const std::string& text) {
    std::string out;
    out.reserve(text.size() + 8);
    for (std::size_t i = 0; i < text.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[7];
                    std::snprintf(buf, sizeof(buf), "\\u%04x",
                                  static_cast<unsigned int>(c));
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
                break;
        }
    }
    return out;
}

bool writeJsonReport(const std::string& path,
                     const std::vector<ScenarioResult>& results,
                     std::string* error) {
    std::ofstream out(path.c_str(), std::ios::trunc);
    if (!out.is_open()) {
        *error = "cannot open report: " + path;
        return false;
    }
    int ok = 0;
    int failed = 0;
    int checks = 0;
    int passed = 0;
    out << "{\n  \"scenarios\": [\n";
    for (std::size_t i = 0; i < results.size(); ++i) {
        const ScenarioResult& result = results[i];
        checks += result.checks;
        passed += result.passed;
        if (result.ok()) {
            ++ok;
        } else {
            ++failed;
        }
        out << "    {\"name\": \"" << jsonEscape(result.name)
            << "\", \"turns\": " << result.turns
            << ", \"checks\": " << result.checks
            << ", \"passed\": " << result.passed
            << ", \"ok\": " << (result.ok() ? "true" : "false")
            << ", \"failures\": [";
        for (std::size_t j = 0; j < result.failures.size(); ++j) {
            const ScenarioFailure& failure = result.failures[j];
            if (j != 0) {
                out << ", ";
            }
            out << "{\"turn\": " << failure.turn
                << ", \"check\": \"" << jsonEscape(failure.check)
                << "\", \"detail\": \"" << jsonEscape(failure.detail) << "\"}";
        }
        out << "], \"turnResults\": [";
        for (std::size_t j = 0; j < result.turnResults.size(); ++j) {
            const ScenarioTurnResult& turn = result.turnResults[j];
            if (j != 0) {
                out << ", ";
            }
            out << "{\"turn\": " << turn.turn
                << ", \"user\": \"" << jsonEscape(turn.user)
                << "\", \"prompt\": \"" << jsonEscape(turn.prompt)
                << "\", \"contextTrace\": "
                << edai::contextTraceToJson(turn.contextTrace)
                << ", \"raw\": \"" << jsonEscape(turn.raw)
                << "\", \"visible\": \"" << jsonEscape(turn.visible)
                << "\", \"jsonParsed\": " << (turn.jsonParsed ? "true" : "false")
                << ", \"jsonError\": \"" << jsonEscape(turn.jsonError)
                << "\", \"usedActionTool\": " << (turn.usedActionTool ? "true" : "false")
                << ", \"actionItem\": \"" << jsonEscape(turn.actionItem)
                << "\", \"usedQuestTool\": " << (turn.usedQuestTool ? "true" : "false")
                << ", \"questName\": \"" << jsonEscape(turn.questName)
                << "\", \"usedMemoryTool\": " << (turn.usedMemoryTool ? "true" : "false")
                << ", \"toolQuery\": \"" << jsonEscape(turn.toolQuery)
                << "\", \"facts\": [";
            for (std::size_t k = 0; k < turn.facts.size(); ++k) {
                if (k != 0) {
                    out << ", ";
                }
                out << "\"" << jsonEscape(turn.facts[k]) << "\"";
            }
            out << "], \"affection\": " << turn.affection
                << ", \"trust\": " << turn.trust
                << ", \"relationDebt\": " << turn.relationDebt
                << ", \"grudge\": " << turn.grudge << "}";
        }
        out << "]}";
        if (i + 1 < results.size()) {
            out << ",";
        }
        out << "\n";
    }
    out << "  ],\n  \"summary\": {\"scenarios\": " << results.size()
        << ", \"passed\": " << ok << ", \"failed\": " << failed
        << ", \"checks\": " << checks << ", \"passedChecks\": " << passed
        << "}\n}\n";
    if (!out) {
        *error = "failed to write report: " + path;
        return false;
    }
    return true;
}

void writeSftLines(std::ostream& out, const Scenario& scenario,
                   const ScenarioResult& result) {
    const std::size_t count =
        std::min(scenario.turns.size(), result.turnResults.size());
    const std::string persona =
        std::filesystem::path(scenario.personaPath).filename().string();
    for (std::size_t i = 0; i < count; ++i) {
        const ScenarioTurn& turn = scenario.turns[i];
        const ScenarioTurnResult& turnResult = result.turnResults[i];
        if (!turn.expectJson || turn.mockReplies.empty() ||
            turnResult.prompt.empty()) {
            continue;
        }
        const std::string& completion = turn.mockReplies.back();
        if (completion.empty()) {
            continue;
        }
        if (scenario.enableTools) {
            const std::string intentCompletion =
                turn.intentReply.empty() ? "NONE" : turn.intentReply;
            out << "{\"schema\": \"planetes.npc.v1\", \"kind\": \"intent\", "
                << "\"scenario\": \"" << jsonEscape(scenario.name)
                << "\", \"turn\": " << (i + 1)
                << ", \"persona\": \"" << jsonEscape(persona)
                << "\", \"prompt\": \"" << jsonEscape(IntentClassifier::buildPrompt(turn.user))
                << "\", \"completion\": \"" << jsonEscape(intentCompletion)
                << "\"}\n";
        }
        out << "{\"schema\": \"planetes.npc.v1\", \"kind\": \"dialogue\", "
            << "\"scenario\": \"" << jsonEscape(scenario.name)
            << "\", \"turn\": " << (i + 1)
            << ", \"persona\": \"" << jsonEscape(persona)
            << "\", \"tools\": " << (scenario.enableTools ? "true" : "false")
            << ", \"prompt\": \"" << jsonEscape(turnResult.prompt)
            << "\", \"completion\": \"" << jsonEscape(completion)
            << "\"}\n";
    }
}

}  // namespace

int main(int argc, char** argv) {
    std::vector<std::string> scenarioPaths;
    std::vector<std::string> scenarioDirs;
    std::string modelPath;
    std::string workDir = "testdata/scenario_eval";
    std::string jsonReportPath;
    std::string sftPath;
    bool forceMock = false;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--scenario" && i + 1 < argc) {
            scenarioPaths.push_back(argv[++i]);
        } else if (arg == "--scenario-dir" && i + 1 < argc) {
            scenarioDirs.push_back(argv[++i]);
        } else if (arg == "--model" && i + 1 < argc) {
            modelPath = argv[++i];
        } else if (arg == "--workdir" && i + 1 < argc) {
            workDir = argv[++i];
        } else if (arg == "--json-report" && i + 1 < argc) {
            jsonReportPath = argv[++i];
        } else if (arg == "--sft-jsonl" && i + 1 < argc) {
            sftPath = argv[++i];
        } else if (arg == "--mock") {
            forceMock = true;
        } else if (arg == "--help" || arg == "-h") {
            printUsage();
            return 0;
        } else {
            std::cerr << "unknown argument: " << arg << "\n";
            printUsage();
            return 2;
        }
    }
    for (std::size_t i = 0; i < scenarioDirs.size(); ++i) {
        std::error_code ec;
        for (const std::filesystem::directory_entry& entry :
             std::filesystem::directory_iterator(scenarioDirs[i], ec)) {
            if (entry.is_regular_file() && entry.path().extension() == ".scn") {
                scenarioPaths.push_back(entry.path().string());
            }
        }
        if (ec) {
            std::cerr << "cannot read scenario dir: " << scenarioDirs[i] << ": "
                      << ec.message() << "\n";
            return 2;
        }
    }
    std::sort(scenarioPaths.begin(), scenarioPaths.end());
    if (scenarioPaths.empty()) {
        printUsage();
        return 2;
    }

    MockLlmEngine mock;
    std::unique_ptr<LlamaCppEngine> llama;
    ILlmEngine* engine = &mock;
    if (!forceMock && !modelPath.empty()) {
        LlmConfig config = LlmConfig::fromEnvOrDefaults();
        config.modelPath = modelPath;
        llama.reset(new LlamaCppEngine(config));
        if (!llama->isReady()) {
            std::cerr << "model not ready: " << llama->lastError() << "\n";
            return 2;
        }
        engine = llama.get();
    }

    std::ofstream sftOut;
    if (!sftPath.empty()) {
        sftOut.open(sftPath.c_str(), std::ios::trunc);
        if (!sftOut.is_open()) {
            std::cerr << "cannot open sft output: " << sftPath << "\n";
            return 2;
        }
    }

    int failed = 0;
    std::vector<ScenarioResult> results;
    for (std::size_t i = 0; i < scenarioPaths.size(); ++i) {
        Scenario scenario;
        std::string error;
        if (!ScenarioEval::load(scenarioPaths[i], &scenario, &error)) {
            std::cerr << "[LOAD FAIL] " << scenarioPaths[i] << ": " << error << "\n";
            ++failed;
            continue;
        }
        const ScenarioResult result = ScenarioEval::run(scenario, engine, workDir);
        results.push_back(result);
        if (sftOut.is_open()) {
            writeSftLines(sftOut, scenario, result);
        }
        std::cout << "[" << (result.ok() ? "PASS" : "FAIL") << "] " << result.name
                  << " turns=" << result.turns << " checks=" << result.checks
                  << " passed=" << result.passed << "\n";
        for (std::size_t j = 0; j < result.failures.size(); ++j) {
            const ScenarioFailure& failure = result.failures[j];
            std::cout << "  turn " << failure.turn << " " << failure.check
                      << ": " << failure.detail << "\n";
        }
        if (!result.ok()) {
            ++failed;
        }
    }
    if (sftOut.is_open()) {
        sftOut.close();
        if (!sftOut) {
            std::cerr << "failed to write sft output: " << sftPath << "\n";
            return 2;
        }
    }
    if (!jsonReportPath.empty()) {
        std::string reportError;
        if (!writeJsonReport(jsonReportPath, results, &reportError)) {
            std::cerr << reportError << "\n";
            return 2;
        }
    }
    if (failed != 0) {
        std::cout << "scenario eval: " << failed << " failed\n";
        return 1;
    }
    std::cout << "scenario eval: all passed\n";
    return 0;
}
