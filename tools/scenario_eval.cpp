#include "LlamaCppEngine.h"
#include "LlmConfig.h"
#include "MockLlmEngine.h"
#include "ScenarioEval.h"

#include <algorithm>
#include <filesystem>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

namespace {

void printUsage() {
    std::cout
        << "Usage: scenario_eval [--scenario <file> | --scenario-dir <dir>] ...\n"
        << "                     [--mock | --model <gguf>] [--workdir <dir>]\n";
}

}  // namespace

int main(int argc, char** argv) {
    std::vector<std::string> scenarioPaths;
    std::vector<std::string> scenarioDirs;
    std::string modelPath;
    std::string workDir = "testdata/scenario_eval";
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

    int failed = 0;
    for (std::size_t i = 0; i < scenarioPaths.size(); ++i) {
        Scenario scenario;
        std::string error;
        if (!ScenarioEval::load(scenarioPaths[i], &scenario, &error)) {
            std::cerr << "[LOAD FAIL] " << scenarioPaths[i] << ": " << error << "\n";
            ++failed;
            continue;
        }
        const ScenarioResult result = ScenarioEval::run(scenario, engine, workDir);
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
    if (failed != 0) {
        std::cout << "scenario eval: " << failed << " failed\n";
        return 1;
    }
    std::cout << "scenario eval: all passed\n";
    return 0;
}
