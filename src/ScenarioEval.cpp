#include "ScenarioEval.h"

#include "DialogueMemory.h"
#include "FeatureFlags.h"
#include "MemoryBank.h"
#include "MockLlmEngine.h"
#include "Persona.h"
#include "PromptBuilder.h"
#include "ResponseGenerator.h"

#include <chrono>
#include <exception>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace {

std::string trim(const std::string& text) {
    const std::string space = " \t\r\n";
    const std::size_t start = text.find_first_not_of(space);
    if (start == std::string::npos) {
        return std::string();
    }
    const std::size_t end = text.find_last_not_of(space);
    return text.substr(start, end - start + 1);
}

bool splitOnce(const std::string& line, char sep, std::string* left, std::string* right) {
    const std::size_t pos = line.find(sep);
    if (pos == std::string::npos) {
        return false;
    }
    *left = trim(line.substr(0, pos));
    *right = trim(line.substr(pos + 1));
    return true;
}

std::string shorten(const std::string& text, std::size_t maxChars = 120) {
    if (text.size() <= maxChars) {
        return text;
    }
    std::size_t cut = maxChars;
    while (cut > 0 && (static_cast<unsigned char>(text[cut]) & 0xC0U) == 0x80U) {
        --cut;
    }
    return text.substr(0, cut) + "...";
}

std::string resolvedPath(const std::filesystem::path& base, const std::string& path) {
    const std::filesystem::path p(path);
    if (p.is_absolute()) {
        return p.string();
    }
    return (base / p).string();
}

void addFailure(ScenarioResult* result, int turn, const std::string& check,
                const std::string& detail) {
    ScenarioFailure failure;
    failure.turn = turn;
    failure.check = check;
    failure.detail = detail;
    result->failures.push_back(failure);
}

void checkContains(ScenarioResult* result, int turn, const std::string& check,
                   const std::string& haystack, const std::string& needle) {
    ++result->checks;
    if (haystack.find(needle) != std::string::npos) {
        ++result->passed;
        return;
    }
    addFailure(result, turn, check, "missing \"" + needle + "\" in \"" +
                                      shorten(haystack) + "\"");
}

void checkNotContains(ScenarioResult* result, int turn, const std::string& check,
                      const std::string& haystack, const std::string& needle) {
    ++result->checks;
    if (haystack.find(needle) == std::string::npos) {
        ++result->passed;
        return;
    }
    addFailure(result, turn, check, "unexpected \"" + needle + "\" in \"" +
                                      shorten(haystack) + "\"");
}

void checkBool(ScenarioResult* result, int turn, const std::string& check,
               bool expected, bool actual) {
    ++result->checks;
    if (expected == actual) {
        ++result->passed;
        return;
    }
    addFailure(result, turn, check,
               std::string("expected ") + (expected ? "true" : "false") + ", got " +
                   (actual ? "true" : "false"));
}

void checkString(ScenarioResult* result, int turn, const std::string& check,
                 const std::string& expected, const std::string& actual) {
    ++result->checks;
    if (expected == actual) {
        ++result->passed;
        return;
    }
    addFailure(result, turn, check,
               "expected \"" + expected + "\", got \"" + shorten(actual) + "\"");
}

void checkInt(ScenarioResult* result, int turn, const std::string& check,
              int expected, int actual) {
    ++result->checks;
    if (expected == actual) {
        ++result->passed;
        return;
    }
    addFailure(result, turn, check, "expected " + std::to_string(expected) +
                                      ", got " + std::to_string(actual));
}

bool parseBool(const std::string& value, bool* out) {
    if (value == "true" || value == "1" || value == "yes") {
        *out = true;
        return true;
    }
    if (value == "false" || value == "0" || value == "no") {
        *out = false;
        return true;
    }
    return false;
}

std::vector<std::string> splitAll(const std::string& text, char sep) {
    std::vector<std::string> parts;
    std::size_t start = 0;
    while (start <= text.size()) {
        const std::size_t pos = text.find(sep, start);
        if (pos == std::string::npos) {
            parts.push_back(trim(text.substr(start)));
            break;
        }
        parts.push_back(trim(text.substr(start, pos - start)));
        start = pos + 1;
    }
    return parts;
}

bool factMatches(const MemoryFacts::Fact& fact, const std::string& spec,
                 const std::string& requiredStatus) {
    const std::vector<std::string> parts = splitAll(spec, ':');
    if (parts.size() >= 2 && !parts[0].empty() && !parts[1].empty()) {
        if (fact.predicate != parts[0]) {
            return false;
        }
        if (fact.object.find(parts[1]) == std::string::npos) {
            return false;
        }
    } else {
        const std::string needle = parts.empty() ? spec : parts[0];
        if (fact.text.find(needle) == std::string::npos &&
            fact.object.find(needle) == std::string::npos &&
            fact.predicate.find(needle) == std::string::npos) {
            return false;
        }
    }
    if (!requiredStatus.empty() && fact.status != requiredStatus) {
        return false;
    }
    return true;
}

std::string dumpFacts(const std::vector<MemoryFacts::Fact>& facts) {
    std::ostringstream oss;
    for (std::size_t i = 0; i < facts.size(); ++i) {
        if (i > 0) {
            oss << "；";
        }
        oss << facts[i].predicate << ":" << facts[i].object << ":"
            << facts[i].status;
    }
    return oss.str();
}

void checkFact(ScenarioResult* result, int turn, const std::string& check,
               const std::vector<MemoryFacts::Fact>& facts, const std::string& spec,
               bool expectedPresent, const std::string& requiredStatus) {
    ++result->checks;
    bool found = false;
    for (std::size_t i = 0; i < facts.size(); ++i) {
        if (factMatches(facts[i], spec, requiredStatus)) {
            found = true;
            break;
        }
    }
    if (found == expectedPresent) {
        ++result->passed;
        return;
    }
    addFailure(result, turn, check,
               std::string(expectedPresent ? "missing fact [" : "unexpected fact [") +
                   spec + "] facts=[" + dumpFacts(facts) + "]");
}


bool parseInt(const std::string& value, int* out) {
    if (value.empty()) {
        return false;
    }
    try {
        std::size_t used = 0;
        const int parsed = std::stoi(value, &used);
        if (used != value.size()) {
            return false;
        }
        *out = parsed;
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

}  // namespace

bool ScenarioEval::load(const std::string& path, Scenario* scenario, std::string* error) {
    if (scenario == nullptr) {
        if (error != nullptr) {
            *error = "scenario is null";
        }
        return false;
    }
    *scenario = Scenario();
    std::ifstream in(path.c_str());
    if (!in.is_open()) {
        if (error != nullptr) {
            *error = "cannot open scenario: " + path;
        }
        return false;
    }

    const std::filesystem::path base = std::filesystem::path(path).parent_path();
    std::string line;
    int lineNo = 0;
    while (std::getline(in, line)) {
        ++lineNo;
        const std::string cleaned = trim(line);
        if (cleaned.empty() || cleaned[0] == '#') {
            continue;
        }
        std::string key;
        std::string value;
        if (!splitOnce(cleaned, '=', &key, &value)) {
            if (error != nullptr) {
                *error = "line " + std::to_string(lineNo) + ": expected key=value";
            }
            return false;
        }
        if (key == "name") {
            scenario->name = value;
        } else if (key == "persona") {
            scenario->personaPath = resolvedPath(base, value);
        } else if (key == "tools") {
            if (!parseBool(value, &scenario->enableTools)) {
                if (error != nullptr) {
                    *error = "line " + std::to_string(lineNo) +
                             ": tools must be true or false";
                }
                return false;
            }
        } else if (key == "affection") {
            if (!parseInt(value, &scenario->affection)) {
                if (error != nullptr) {
                    *error = "line " + std::to_string(lineNo) +
                             ": affection must be an integer";
                }
                return false;
            }
        } else if (key == "game_time") {
            scenario->gameTime = value;
        } else if (key == "location") {
            scenario->location = value;
        } else if (key == "memory") {
            std::string role;
            std::string text;
            if (!splitOnce(value, '|', &role, &text) || role.empty() || text.empty()) {
                if (error != nullptr) {
                    *error = "line " + std::to_string(lineNo) +
                             ": memory must be role|text";
                }
                return false;
            }
            scenario->seedMemory.push_back(std::make_pair(role, text));
        } else if (key == "turn") {
            ScenarioTurn turn;
            turn.user = value;
            scenario->turns.push_back(turn);
        } else if (key == "intent_reply" || key == "mock_reply" ||
                   key == "expect_json" || key == "expect_contains" ||
                   key == "expect_not_contains" || key == "expect_prompt_contains" ||
                   key == "expect_fact" || key == "expect_no_fact" ||
                   key == "expect_fact_status" ||
                   key == "expect_action_tool" || key == "expect_action_item" ||
                   key == "expect_quest_tool" || key == "expect_quest_name" ||
                   key == "expect_memory_tool" || key == "expect_tool_query" ||
                   key == "expect_affection" || key == "expect_trust" ||
                   key == "expect_relation_debt" || key == "expect_grudge") {
            if (scenario->turns.empty()) {
                if (error != nullptr) {
                    *error = "line " + std::to_string(lineNo) + ": " + key +
                             " must follow a turn";
                }
                return false;
            }
            ScenarioTurn& turn = scenario->turns.back();
            if (key == "intent_reply") {
                turn.intentReply = value;
            } else if (key == "mock_reply") {
                turn.mockReplies.push_back(value);
            } else if (key == "expect_json") {
                if (!parseBool(value, &turn.expectJson)) {
                    if (error != nullptr) {
                        *error = "line " + std::to_string(lineNo) +
                                 ": expect_json must be true or false";
                    }
                    return false;
                }
            } else if (key == "expect_contains") {
                turn.expectContains.push_back(value);
            } else if (key == "expect_not_contains") {
                turn.expectNotContains.push_back(value);
            } else if (key == "expect_prompt_contains") {
                turn.expectPromptContains.push_back(value);
            } else if (key == "expect_fact") {
                turn.expectFact.push_back(value);
            } else if (key == "expect_no_fact") {
                turn.expectNoFact.push_back(value);
            } else if (key == "expect_fact_status") {
                turn.expectFactStatus.push_back(value);
            } else if (key == "expect_action_tool") {
                bool expected = false;
                if (!parseBool(value, &expected)) {
                    if (error != nullptr) {
                        *error = "line " + std::to_string(lineNo) +
                                 ": expect_action_tool must be true or false";
                    }
                    return false;
                }
                turn.expectActionTool = expected ? 1 : 0;
            } else if (key == "expect_action_item") {
                turn.expectActionItem = value;
            } else if (key == "expect_quest_tool") {
                bool expected = false;
                if (!parseBool(value, &expected)) {
                    if (error != nullptr) {
                        *error = "line " + std::to_string(lineNo) +
                                 ": expect_quest_tool must be true or false";
                    }
                    return false;
                }
                turn.expectQuestTool = expected ? 1 : 0;
            } else if (key == "expect_quest_name") {
                turn.expectQuestName = value;
            } else if (key == "expect_memory_tool") {
                bool expected = false;
                if (!parseBool(value, &expected)) {
                    if (error != nullptr) {
                        *error = "line " + std::to_string(lineNo) +
                                 ": expect_memory_tool must be true or false";
                    }
                    return false;
                }
                turn.expectMemoryTool = expected ? 1 : 0;
            } else if (key == "expect_tool_query") {
                turn.expectToolQuery = value;
            } else if (key == "expect_trust") {
                if (!parseInt(value, &turn.expectTrust)) {
                    if (error != nullptr) {
                        *error = "line " + std::to_string(lineNo) +
                                 ": expect_trust must be an integer";
                    }
                    return false;
                }
            } else if (key == "expect_relation_debt") {
                if (!parseInt(value, &turn.expectRelationDebt)) {
                    if (error != nullptr) {
                        *error = "line " + std::to_string(lineNo) +
                                 ": expect_relation_debt must be an integer";
                    }
                    return false;
                }
            } else if (key == "expect_grudge") {
                if (!parseInt(value, &turn.expectGrudge)) {
                    if (error != nullptr) {
                        *error = "line " + std::to_string(lineNo) +
                                 ": expect_grudge must be an integer";
                    }
                    return false;
                }
            } else {
                if (!parseInt(value, &turn.expectAffection)) {
                    if (error != nullptr) {
                        *error = "line " + std::to_string(lineNo) +
                                 ": expect_affection must be an integer";
                    }
                    return false;
                }
            }
        } else {
            if (error != nullptr) {
                *error = "line " + std::to_string(lineNo) + ": unknown key " + key;
            }
            return false;
        }
    }

    if (scenario->name.empty()) {
        scenario->name = std::filesystem::path(path).stem().string();
    }
    if (scenario->personaPath.empty()) {
        if (error != nullptr) {
            *error = "scenario has no persona: " + path;
        }
        return false;
    }
    if (scenario->turns.empty()) {
        if (error != nullptr) {
            *error = "scenario has no turns: " + path;
        }
        return false;
    }
    return true;
}

ScenarioResult ScenarioEval::run(const Scenario& scenario, ILlmEngine* engine,
                                 const std::string& workDir) {
    ScenarioResult result;
    result.name = scenario.name;
    if (engine == nullptr) {
        ++result.checks;
        addFailure(&result, 0, "engine", "no LLM engine");
        return result;
    }

    std::filesystem::create_directories(workDir);
    Persona persona;
    if (!persona.loadPersona(scenario.personaPath)) {
        ++result.checks;
        addFailure(&result, 0, "persona", "cannot load " + scenario.personaPath);
        return result;
    }

    if (scenario.affection >= 0) {
        persona.setAffection(scenario.affection);
    }

    FeatureFlags flags;
    flags.enableCache = false;
    flags.enableFunctionCall = scenario.enableTools;
    flags.enableJsonOutput = true;
    flags.enableEmote = true;
    GameContext context;
    context.gameTime = scenario.gameTime;
    context.npcLocation = scenario.location;
    PromptBuilder builder;
    builder.setPersona(&persona);
    builder.setFlags(flags);
    builder.setGameContext(context);

    MemoryBank memory("scenario", workDir);
    memory.clear();
    for (std::size_t i = 0; i < scenario.seedMemory.size(); ++i) {
        memory.appendMemory(scenario.seedMemory[i].first, scenario.seedMemory[i].second,
                            "平静");
    }
    DialogueMemory dialogueMemory(2, MemoryMode::WINDOW_WITH_SUMMARY);

    MockLlmEngine* mock = dynamic_cast<MockLlmEngine*>(engine);
    if (mock != nullptr) {
        mock->setStreamDelay(std::chrono::milliseconds(0));
        mock->clearQueuedReplies();
    }
    std::ostringstream warnings;
    ResponseGenerator generator(17, engine, builder);
    generator.setPersona(&persona);
    generator.setMemoryBank(&memory);
    generator.setAutoMemoryWriteback(true);
    generator.setFlags(flags);
    generator.setGameContextTarget(&context);
    generator.setWarningStream(&warnings);

    for (std::size_t i = 0; i < scenario.turns.size(); ++i) {
        const ScenarioTurn& turn = scenario.turns[i];
        const int turnNo = static_cast<int>(i) + 1;
        ++result.turns;
        if (mock != nullptr && scenario.enableTools) {
            mock->enqueueReply(turn.intentReply.empty() ? "NONE" : turn.intentReply);
        }
        if (mock != nullptr) {
            for (std::size_t j = 0; j < turn.mockReplies.size(); ++j) {
                mock->enqueueReply(turn.mockReplies[j]);
            }
        }
        persona.applyUserInput(turn.user);
        generator.setGameContext(context);
        memory.appendMemory("user", turn.user, "平静");
        const std::vector<KnowledgeBase::Hit> noHits;
        const ResponseGenerator::GenerateResult reply =
            generator.generateWithContext(turn.user, noHits, nullptr,
                                          &dialogueMemory, "平静");
        const std::string visible =
            reply.displayText.empty() ? reply.text : reply.displayText;

        ++result.checks;
        if (reply.jsonParsed == turn.expectJson) {
            ++result.passed;
        } else {
            addFailure(&result, turnNo, "json",
                       std::string("expected ") + (turn.expectJson ? "valid" : "invalid") +
                           " JSON, error=" + reply.jsonError);
        }
        for (std::size_t j = 0; j < turn.expectContains.size(); ++j) {
            checkContains(&result, turnNo, "contains", visible, turn.expectContains[j]);
        }
        for (std::size_t j = 0; j < turn.expectNotContains.size(); ++j) {
            checkNotContains(&result, turnNo, "not_contains", visible,
                             turn.expectNotContains[j]);
        }
        for (std::size_t j = 0; j < turn.expectPromptContains.size(); ++j) {
            checkContains(&result, turnNo, "prompt_contains", reply.prompt,
                          turn.expectPromptContains[j]);
        }
        // Assertions inspect the whole fact store. Query-ranked search is for
        // prompt injection, not for deciding whether a fact exists.
        const std::vector<MemoryFacts::Fact> allFacts =
            memory.searchFacts("", 4096, false);
        const std::vector<MemoryFacts::Fact> activeFacts =
            memory.searchFacts("", 4096, true);
        for (std::size_t j = 0; j < turn.expectFact.size(); ++j) {
            checkFact(&result, turnNo, "fact", allFacts, turn.expectFact[j], true, "");
        }
        for (std::size_t j = 0; j < turn.expectNoFact.size(); ++j) {
            checkFact(&result, turnNo, "no_fact", activeFacts, turn.expectNoFact[j],
                      false, "");
        }
        for (std::size_t j = 0; j < turn.expectFactStatus.size(); ++j) {
            const std::vector<std::string> parts = splitAll(turn.expectFactStatus[j], ':');
            if (parts.size() < 3) {
                ++result.checks;
                addFailure(&result, turnNo, "fact_status",
                           "expected predicate:object:status, got " +
                               turn.expectFactStatus[j]);
                continue;
            }
            const std::string spec = parts[0] + ":" + parts[1];
            checkFact(&result, turnNo, "fact_status", allFacts, spec, true, parts[2]);
        }
        if (turn.expectActionTool >= 0) {
            checkBool(&result, turnNo, "action_tool", turn.expectActionTool != 0,
                      reply.usedActionTool);
        }
        if (!turn.expectActionItem.empty()) {
            checkString(&result, turnNo, "action_item", turn.expectActionItem,
                        reply.actionItem);
        }
        if (turn.expectQuestTool >= 0) {
            checkBool(&result, turnNo, "quest_tool", turn.expectQuestTool != 0,
                      reply.usedQuestTool);
        }
        if (!turn.expectQuestName.empty()) {
            checkString(&result, turnNo, "quest_name", turn.expectQuestName,
                        reply.questName);
        }
        if (turn.expectMemoryTool >= 0) {
            checkBool(&result, turnNo, "memory_tool", turn.expectMemoryTool != 0,
                      reply.usedMemoryTool);
        }
        if (!turn.expectToolQuery.empty()) {
            checkString(&result, turnNo, "tool_query", turn.expectToolQuery,
                        reply.toolQuery);
        }
        if (turn.expectAffection >= 0) {
            checkInt(&result, turnNo, "affection", turn.expectAffection,
                     persona.affection());
        }
        const RelationshipBook::Relation relation = memory.relation("player");
        if (turn.expectTrust != -999) {
            checkInt(&result, turnNo, "trust", turn.expectTrust, relation.trust);
        }
        if (turn.expectRelationDebt != -999) {
            checkInt(&result, turnNo, "relation_debt", turn.expectRelationDebt,
                     relation.debt);
        }
        if (turn.expectGrudge != -999) {
            checkInt(&result, turnNo, "grudge", turn.expectGrudge, relation.grudge);
        }

        ScenarioTurnResult turnResult;
        turnResult.turn = turnNo;
        turnResult.user = turn.user;
        turnResult.prompt = reply.prompt;
        turnResult.contextTrace = generator.lastContextTrace();
        turnResult.raw = reply.rawModelText;
        turnResult.visible = visible;
        turnResult.jsonParsed = reply.jsonParsed;
        turnResult.jsonError = reply.jsonError;
        turnResult.usedActionTool = reply.usedActionTool;
        turnResult.actionItem = reply.actionItem;
        turnResult.usedQuestTool = reply.usedQuestTool;
        turnResult.questName = reply.questName;
        turnResult.usedMemoryTool = reply.usedMemoryTool;
        turnResult.toolQuery = reply.toolQuery;
        for (std::size_t j = 0; j < allFacts.size(); ++j) {
            turnResult.facts.push_back(allFacts[j].predicate + ":" +
                                       allFacts[j].object + ":" +
                                       allFacts[j].status);
        }
        turnResult.affection = persona.affection();
        turnResult.trust = relation.trust;
        turnResult.relationDebt = relation.debt;
        turnResult.grudge = relation.grudge;
        result.turnResults.push_back(turnResult);

        if (reply.mode != ResponseGenerator::GenerateMode::TalkRefused &&
            reply.mode != ResponseGenerator::GenerateMode::SecurityBlocked) {
            const std::string plainReply =
                reply.emoteDialogue.empty() ? reply.text : reply.emoteDialogue;
            const std::string historyReply =
                reply.jsonParsed && !reply.canonicalJson.empty()
                    ? reply.canonicalJson
                    : plainReply;
            dialogueMemory.addUser(turn.user);
            dialogueMemory.addAssistant(historyReply, plainReply);
        }
        if (reply.mode != ResponseGenerator::GenerateMode::TalkRefused) {
            persona.applyTalkTurn("平静");
        }
    }
    return result;
}
