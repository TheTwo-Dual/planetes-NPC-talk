#include "RelationshipBook.h"

#include "AtomicFile.h"
#include "InputValidator.h"
#include "Tokenizer.h"

#include <algorithm>
#include <fstream>
#include <sstream>

namespace {

std::string joinChars(const std::vector<std::string>& chars) {
    std::string out;
    for (std::size_t i = 0; i < chars.size(); ++i) {
        out += chars[i];
    }
    return out;
}

std::string firstChars(const std::string& text, std::size_t count) {
    const std::vector<std::string> chars = Tokenizer::splitUtf8Chars(text);
    if (chars.size() <= count) {
        return text;
    }
    return joinChars(std::vector<std::string>(
        chars.begin(), chars.begin() + static_cast<std::ptrdiff_t>(count)));
}

int clampInt(int value, int low, int high) {
    return std::max(low, std::min(high, value));
}

}  // namespace

RelationshipBook::RelationshipBook(std::string role, std::string directory)
    : role_(trim(role)),
      directory_(directory.empty() ? std::string(".") : directory) {
    rebuildFilePath();
}

void RelationshipBook::rebuildFilePath() {
    std::string component = sanitizeField(role_);
    for (std::size_t i = 0; i < component.size(); ++i) {
        const char c = component[i];
        if (c == '/' || c == '\\' || c == ':' || c == '?' || c == '*' ||
            c == '"' || c == '<' || c == '>') {
            component[i] = '_';
        }
    }
    if (component.empty()) {
        component = "role";
    }
    filePath_ = directory_ + "/relationship_" + component + ".txt";
}

bool RelationshipBook::load() {
    relations_.clear();
    lastWriteFailed_ = false;
    std::ifstream in(filePath_.c_str());
    if (!in.is_open()) {
        return false;
    }
    std::string line;
    while (std::getline(in, line)) {
        line = trim(line);
        if (edai::schema::isHeader(line)) {
            const edai::schema::Header parsed = edai::schema::parseHeader(line);
            if (!edai::schema::accepts(parsed,
                                       edai::schema::kRelationshipBookName,
                                       kSchemaVersion)) {
                relations_.clear();
                return false;
            }
            continue;
        }
        if (line.empty() || line[0] == '#') {
            continue;
        }
        std::vector<std::string> parts;
        std::size_t start = 0;
        for (int i = 0; i < 5; ++i) {
            const std::size_t pos = line.find('|', start);
            if (pos == std::string::npos) {
                break;
            }
            parts.push_back(line.substr(start, pos - start));
            start = pos + 1;
        }
        parts.push_back(line.substr(start));
        if (parts.size() != 6) {
            continue;
        }
        Relation relation;
        relation.target = trim(parts[0]);
        try {
            relation.trust = std::stoi(parts[1]);
            relation.debt = std::stoi(parts[2]);
            relation.grudge = std::stoi(parts[3]);
            relation.lastTurn = std::stoi(parts[4]);
        } catch (const std::exception&) {
            continue;
        }
        relation.note = parts[5];
        relation.trust = clampInt(relation.trust, -100, 100);
        relation.debt = clampInt(relation.debt, 0, 999);
        relation.grudge = clampInt(relation.grudge, 0, 100);
        if (!relation.target.empty()) {
            relations_.push_back(relation);
        }
    }
    return !relations_.empty();
}

bool RelationshipBook::flush() {
    std::ostringstream out;
    out << edai::schema::header(edai::schema::kRelationshipBookName,
                                kSchemaVersion)
        << "\n";
    for (std::size_t i = 0; i < relations_.size(); ++i) {
        const Relation& relation = relations_[i];
        out << sanitizeField(relation.target) << "|"
            << relation.trust << "|"
            << relation.debt << "|"
            << relation.grudge << "|"
            << relation.lastTurn << "|"
            << sanitizeField(relation.note) << "\n";
    }
    lastWriteFailed_ = !edai::atomicWriteFile(filePath_, out.str());
    return !lastWriteFailed_;
}

bool RelationshipBook::switchRole(const std::string& role,
                                  const std::string& directory) {
    role_ = trim(role);
    directory_ = directory.empty() ? std::string(".") : directory;
    rebuildFilePath();
    return load();
}

void RelationshipBook::clear() {
    relations_.clear();
    flush();
}

RelationshipBook::Relation RelationshipBook::get(const std::string& target) const {
    const std::string cleaned = trim(target);
    for (std::size_t i = 0; i < relations_.size(); ++i) {
        if (relations_[i].target == cleaned) {
            return relations_[i];
        }
    }
    Relation relation;
    relation.target = cleaned;
    return relation;
}

bool RelationshipBook::adjust(const std::string& target, int trustDelta,
                              int debtDelta, int grudgeDelta,
                              const std::string& note, int turn) {
    lastWriteFailed_ = false;
    const std::string cleaned = trim(target);
    if (cleaned.empty() || (trustDelta == 0 && debtDelta == 0 && grudgeDelta == 0)) {
        return false;
    }
    Relation* relation = nullptr;
    for (std::size_t i = 0; i < relations_.size(); ++i) {
        if (relations_[i].target == cleaned) {
            relation = &relations_[i];
            break;
        }
    }
    if (relation == nullptr) {
        Relation fresh;
        fresh.target = cleaned;
        relations_.push_back(fresh);
        relation = &relations_.back();
    }
    relation->trust = clampInt(relation->trust + trustDelta, -100, 100);
    relation->debt = clampInt(relation->debt + debtDelta, 0, 999);
    relation->grudge = clampInt(relation->grudge + grudgeDelta, 0, 100);
    relation->lastTurn = turn;
    if (!note.empty()) {
        relation->note = trim(note);
    }
    return flush();
}

bool RelationshipBook::applyTurn(const std::string& userInput,
                                 const std::string& assistantReply, int turn) {
    return applyTurnFor("player", userInput, assistantReply, turn);
}

bool RelationshipBook::applyTurnFor(const std::string& target,
                                    const std::string& userInput,
                                    const std::string& assistantReply, int turn) {
    int trustDelta = 0;
    int debtDelta = 0;
    int grudgeDelta = 0;

    if (containsAny(userInput, {"谢谢", "多谢", "感谢", "救了我", "救过我",
                                "帮了我", "帮过我", "照顾", "守信"})) {
        trustDelta += 1;
    }
    if (containsAny(userInput, {"骗", "撒谎", "偷", "威胁", "食言", "不还",
                                "滚开", "滚出去"})) {
        trustDelta -= 2;
        grudgeDelta += 1;
    }
    if (containsAny(userInput, {"对不起", "抱歉", "我错了"})) {
        grudgeDelta -= 1;
    }
    if (containsAny(userInput, {"欠你个人情", "欠你一次", "算我欠你"})) {
        debtDelta += 1;
    }
    if (containsAny(userInput, {"还你", "还债", "还钱", "还清"})) {
        debtDelta -= 1;
    }
    if (containsAny(userInput, {"答应", "我会", "下次", "以后"})) {
        trustDelta += 1;
    }
    if (containsAny(assistantReply, {"拒绝", "滚开", "滚出去"})) {
        grudgeDelta += 1;
    }

    const std::string note = firstChars(trim(userInput), 24);
    return adjust(target, trustDelta, debtDelta, grudgeDelta, note, turn);
}

std::string RelationshipBook::formatForPrompt(const std::string& target,
                                              int tokenBudget) const {
    if (tokenBudget <= 0) {
        return std::string();
    }
    const Relation relation = get(target);
    if (relation.trust == 0 && relation.debt == 0 && relation.grudge == 0 &&
        relation.note.empty()) {
        return std::string();
    }

    const std::string label = trim(target) == "player" ? "玩家" : trim(target);
    std::ostringstream out;
    out << "【你对" << label << "的关系】";
    bool wrote = false;
    if (relation.trust != 0) {
        out << "信任" << (relation.trust > 0 ? "+" : "") << relation.trust;
        wrote = true;
    }
    if (relation.debt != 0) {
        if (wrote) {
            out << "，";
        }
        out << "人情债 " << relation.debt;
        wrote = true;
    }
    if (relation.grudge != 0) {
        if (wrote) {
            out << "，";
        }
        out << "恩怨 " << relation.grudge;
        wrote = true;
    }
    if (!relation.note.empty()) {
        if (wrote) {
            out << "；";
        }
        out << "最近：" << relation.note;
    }
    std::string text = out.str();
    if (estimateTokens(text) > tokenBudget) {
        text = "【你对" + label + "的关系】";
        if (relation.trust != 0) {
            text += "信任" + std::string(relation.trust > 0 ? "+" : "") +
                    std::to_string(relation.trust);
        }
        if (relation.debt != 0) {
            text += "，人情债 " + std::to_string(relation.debt);
        }
        if (relation.grudge != 0) {
            text += "，恩怨 " + std::to_string(relation.grudge);
        }
    }
    return text;
}

std::vector<RelationshipBook::Relation> RelationshipBook::all() const {
    return relations_;
}

std::size_t RelationshipBook::size() const {
    return relations_.size();
}

bool RelationshipBook::lastWriteFailed() const {
    return lastWriteFailed_;
}

const std::string& RelationshipBook::filePath() const {
    return filePath_;
}

std::string RelationshipBook::sanitizeField(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '|' || c == '\n' || c == '\r') {
            out.push_back(' ');
        } else {
            out.push_back(c);
        }
    }
    return InputValidator::neutralizeChatMl(out);
}

std::string RelationshipBook::trim(const std::string& text) {
    const std::string space = " \t\r\n";
    const std::size_t start = text.find_first_not_of(space);
    if (start == std::string::npos) {
        return std::string();
    }
    const std::size_t end = text.find_last_not_of(space);
    return text.substr(start, end - start + 1);
}

bool RelationshipBook::containsAny(const std::string& text,
                                   const std::vector<std::string>& needles) {
    for (std::size_t i = 0; i < needles.size(); ++i) {
        if (text.find(needles[i]) != std::string::npos) {
            return true;
        }
    }
    return false;
}

int RelationshipBook::estimateTokens(const std::string& text) {
    const std::vector<std::string> chars = Tokenizer::splitUtf8Chars(text);
    int tokens = 0;
    for (std::size_t i = 0; i < chars.size(); ++i) {
        if (chars[i].empty()) {
            continue;
        }
        const unsigned char b0 = static_cast<unsigned char>(chars[i][0]);
        if (b0 < 0x80) {
            if (b0 != ' ' && b0 != '\t' && b0 != '\r' && b0 != '\n') {
                tokens += 1;
            }
        } else {
            tokens += 2;
        }
    }
    return tokens > 0 ? tokens : (text.empty() ? 0 : 1);
}
