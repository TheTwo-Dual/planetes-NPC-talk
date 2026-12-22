#include "MemoryFacts.h"

#include "AtomicFile.h"
#include "InputValidator.h"
#include "Tokenizer.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace {

const std::vector<std::string>& objectPrefixes() {
    static const std::vector<std::string> kPrefixes = {
        "这把", "那把", "一把", "这块", "那块", "这个", "那个",
        "我的", "你的", "他的", "她的", "先", "就", "把", "将"
    };
    return kPrefixes;
}

const std::vector<std::string>& objectSuffixes() {
    static const std::vector<std::string> kSuffixes = {"先", "吧", "了", "啊"};
    return kSuffixes;
}

std::string joinChars(const std::vector<std::string>& chars) {
    std::string out;
    for (std::size_t i = 0; i < chars.size(); ++i) {
        out += chars[i];
    }
    return out;
}

std::string takeLastChars(const std::string& text, std::size_t count) {
    const std::vector<std::string> chars = Tokenizer::splitUtf8Chars(text);
    if (chars.size() <= count) {
        return text;
    }
    return joinChars(std::vector<std::string>(chars.end() - static_cast<std::ptrdiff_t>(count),
                                              chars.end()));
}

std::string takeFirstChars(const std::string& text, std::size_t count) {
    const std::vector<std::string> chars = Tokenizer::splitUtf8Chars(text);
    if (chars.size() <= count) {
        return text;
    }
    return joinChars(std::vector<std::string>(chars.begin(),
                                              chars.begin() + static_cast<std::ptrdiff_t>(count)));
}

std::size_t findFirstOf(const std::string& text, const std::string& marks,
                        std::size_t start) {
    std::size_t best = std::string::npos;
    const std::vector<std::string> chars = Tokenizer::splitUtf8Chars(marks);
    for (std::size_t i = 0; i < chars.size(); ++i) {
        const std::size_t pos = text.find(chars[i], start);
        if (pos != std::string::npos && (best == std::string::npos || pos < best)) {
            best = pos;
        }
    }
    return best;
}

std::size_t findAfterLastOf(const std::string& text, const std::string& marks) {
    std::size_t bestPos = std::string::npos;
    std::size_t bestLen = 0;
    const std::vector<std::string> chars = Tokenizer::splitUtf8Chars(marks);
    for (std::size_t i = 0; i < chars.size(); ++i) {
        const std::size_t pos = text.rfind(chars[i]);
        if (pos != std::string::npos &&
            (bestPos == std::string::npos || pos > bestPos)) {
            bestPos = pos;
            bestLen = chars[i].size();
        }
    }
    return bestPos == std::string::npos ? std::string::npos : bestPos + bestLen;
}

bool startsWith(const std::string& text, const std::string& prefix) {
    return text.size() >= prefix.size() && text.compare(0, prefix.size(), prefix) == 0;
}

bool endsWith(const std::string& text, const std::string& suffix) {
    return text.size() >= suffix.size() &&
           text.compare(text.size() - suffix.size(), suffix.size(), suffix) == 0;
}

bool singleValuedPredicate(const std::string& predicate) {
    return predicate == "identity" || predicate == "debt" ||
           predicate == "impression";
}

std::string formatDouble(double value) {
    std::ostringstream oss;
    oss.setf(std::ios::fixed);
    oss.precision(2);
    oss << value;
    return oss.str();
}

}  // namespace

MemoryFacts::MemoryFacts(std::string role, std::string directory)
    : role_(trim(role)),
      directory_(directory.empty() ? std::string(".") : directory) {
    rebuildFilePath();
}

void MemoryFacts::rebuildFilePath() {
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
    filePath_ = directory_ + "/memory_facts_" + component + ".txt";
}

bool MemoryFacts::load() {
    facts_.clear();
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
            if (!edai::schema::accepts(parsed, edai::schema::kMemoryFactsName,
                                       kSchemaVersion)) {
                facts_.clear();
                return false;
            }
            continue;
        }
        if (line.empty() || line[0] == '#') {
            continue;
        }
        std::vector<std::string> parts;
        std::size_t start = 0;
        while (true) {
            const std::size_t pos = line.find('|', start);
            if (pos == std::string::npos) {
                parts.push_back(line.substr(start));
                break;
            }
            parts.push_back(line.substr(start, pos - start));
            start = pos + 1;
        }
        if (parts.size() != 11 && parts.size() != 14) {
            continue;
        }
        Fact fact;
        fact.subject = parts[0];
        fact.predicate = parts[1];
        fact.object = parts[2];
        fact.source = parts[3].empty() ? "heard" : parts[3];
        fact.status = parts[4].empty() ? "active" : parts[4];
        try {
            fact.confidence = std::stod(parts[5]);
            fact.importance = std::stod(parts[6]);
            fact.turn = std::stoi(parts[7]);
        } catch (const std::exception&) {
            fact.confidence = 0.9;
            fact.importance = 0.5;
            fact.turn = 0;
        }
        fact.gameTime = parts[8];
        fact.location = parts[9];
        fact.text = parts[10];
        if (parts.size() == 14) {
            fact.origin = parts[11];
            fact.heardFrom = parts[12];
            try {
                fact.hops = std::stoi(parts[13]);
            } catch (const std::exception&) {
                fact.hops = 0;
            }
        }
        if (!fact.subject.empty() && !fact.predicate.empty() && !fact.object.empty()) {
            facts_.push_back(fact);
        }
    }
    return !facts_.empty();
}

bool MemoryFacts::flush() {
    std::ostringstream out;
    out << edai::schema::header(edai::schema::kMemoryFactsName, kSchemaVersion)
        << "\n";
    for (std::size_t i = 0; i < facts_.size(); ++i) {
        const Fact& fact = facts_[i];
        out << sanitizeField(fact.subject) << "|"
            << sanitizeField(fact.predicate) << "|"
            << sanitizeField(fact.object) << "|"
            << sanitizeField(fact.source) << "|"
            << sanitizeField(fact.status) << "|"
            << formatDouble(fact.confidence) << "|"
            << formatDouble(fact.importance) << "|"
            << fact.turn << "|"
            << sanitizeField(fact.gameTime) << "|"
            << sanitizeField(fact.location) << "|"
            << sanitizeField(fact.text) << "|"
            << sanitizeField(fact.origin) << "|"
            << sanitizeField(fact.heardFrom) << "|"
            << fact.hops << "\n";
    }
    lastWriteFailed_ = !edai::atomicWriteFile(filePath_, out.str());
    return !lastWriteFailed_;
}

bool MemoryFacts::switchRole(const std::string& role, const std::string& directory) {
    role_ = trim(role);
    directory_ = directory.empty() ? std::string(".") : directory;
    rebuildFilePath();
    return load();
}

bool MemoryFacts::addOrUpdate(const Fact& input) {
    lastWriteFailed_ = false;
    Fact fact = input;
    fact.subject = sanitizeField(trim(fact.subject));
    fact.predicate = sanitizeField(trim(fact.predicate));
    fact.object = sanitizeField(trim(fact.object));
    fact.text = sanitizeField(trim(fact.text));
    fact.gameTime = sanitizeField(fact.gameTime);
    fact.location = sanitizeField(fact.location);
    fact.origin = sanitizeField(fact.origin);
    fact.heardFrom = sanitizeField(fact.heardFrom);
    if (fact.subject.empty() || fact.predicate.empty() || fact.object.empty() ||
        fact.text.empty()) {
        return false;
    }
    if (fact.source.empty()) {
        fact.source = "heard";
    }
    if (fact.status.empty()) {
        fact.status = "active";
    }
    if (fact.confidence < 0.0) {
        fact.confidence = 0.0;
    } else if (fact.confidence > 1.0) {
        fact.confidence = 1.0;
    }
    if (fact.importance < 0.0) {
        fact.importance = 0.0;
    } else if (fact.importance > 1.0) {
        fact.importance = 1.0;
    }
    const std::string key = keyOf(fact);
    if (singleValuedPredicate(fact.predicate) && fact.source != "rumor") {
        for (std::size_t i = 0; i < facts_.size(); ++i) {
            Fact& existing = facts_[i];
            if (existing.subject != fact.subject ||
                existing.predicate != fact.predicate ||
                keyOf(existing) == key || existing.status != "active" ||
                existing.source == "rumor") {
                continue;
            }
            // Keep the old version on disk; active retrieval only sees the new one.
            existing.status = "superseded";
        }
    }
    for (std::size_t i = 0; i < facts_.size(); ++i) {
        if (keyOf(facts_[i]) != key) {
            continue;
        }
        Fact& existing = facts_[i];
        if (existing.source != "rumor" && fact.source == "rumor") {
            return flush();
        }
        existing.text = fact.text;
        existing.source = fact.source;
        existing.status = fact.status;
        existing.gameTime = fact.gameTime;
        existing.location = fact.location;
        existing.confidence = std::max(existing.confidence, fact.confidence);
        existing.importance = std::max(existing.importance, fact.importance);
        existing.turn = std::max(existing.turn, fact.turn);
        if (!fact.origin.empty()) {
            existing.origin = fact.origin;
        }
        if (!fact.heardFrom.empty()) {
            existing.heardFrom = fact.heardFrom;
        }
        existing.hops = std::max(existing.hops, fact.hops);
        return flush();
    }
    facts_.push_back(fact);
    if (facts_.size() > kMaxFacts) {
        std::size_t victim = 0;
        for (std::size_t i = 0; i < facts_.size(); ++i) {
            if (facts_[i].status != "active") {
                victim = i;
                break;
            }
            if (facts_[i].importance < facts_[victim].importance) {
                victim = i;
            }
        }
        facts_.erase(facts_.begin() + static_cast<std::ptrdiff_t>(victim));
    }
    return flush();
}

bool MemoryFacts::markStatus(const std::string& subject, const std::string& predicate,
                             const std::string& object, const std::string& status) {
    lastWriteFailed_ = false;
    const std::string key = trim(subject) + "|" + trim(predicate) + "|" + trim(object);
    for (std::size_t i = 0; i < facts_.size(); ++i) {
        if (keyOf(facts_[i]) == key) {
            facts_[i].status = trim(status).empty() ? "active" : trim(status);
            return flush();
        }
    }
    return false;
}

std::vector<MemoryFacts::Fact> MemoryFacts::search(const std::string& query, int topK,
                                                  bool activeOnly) const {
    std::vector<Fact> hits;
    if (topK <= 0) {
        return hits;
    }
    Tokenizer tokenizer;
    const std::vector<std::string> queryTokens =
        query.empty() ? std::vector<std::string>() : tokenizer.tokenize(query).allTokens;

    struct Ranked {
        Fact fact;
        int score;
    };
    std::vector<Ranked> ranked;
    for (std::size_t i = 0; i < facts_.size(); ++i) {
        const Fact& fact = facts_[i];
        if (activeOnly && fact.status != "active") {
            continue;
        }
        int score = static_cast<int>(fact.importance * 6.0 + fact.confidence * 3.0);
        if (fact.turn > 0) {
            score += std::min(3, fact.turn / 5);
        }
        if (!query.empty()) {
            if (!fact.object.empty() && query.find(fact.object) != std::string::npos) {
                score += 12;
            }
            const std::string haystack = fact.text + " " + fact.object + " " +
                                         fact.predicate + " " + fact.subject;
            for (std::size_t j = 0; j < queryTokens.size(); ++j) {
                if (queryTokens[j].size() < 2) {
                    continue;
                }
                if (haystack.find(queryTokens[j]) != std::string::npos) {
                    score += 2;
                }
            }
            if (score <= 9) {
                continue;
            }
        }
        Ranked entry;
        entry.fact = fact;
        entry.score = score;
        ranked.push_back(entry);
    }
    std::sort(ranked.begin(), ranked.end(), [](const Ranked& a, const Ranked& b) {
        if (a.score != b.score) {
            return a.score > b.score;
        }
        return a.fact.turn > b.fact.turn;
    });
    for (std::size_t i = 0; i < ranked.size() && static_cast<int>(hits.size()) < topK; ++i) {
        hits.push_back(ranked[i].fact);
    }
    return hits;
}

std::string MemoryFacts::formatForPrompt(const std::string& query, int topK,
                                         int tokenBudget) const {
    std::vector<Fact> hits = search(query, topK, true);
    if (static_cast<int>(hits.size()) < topK && !query.empty()) {
        const std::vector<Fact> recent = search("", topK, true);
        for (std::size_t i = 0; i < recent.size() &&
                                static_cast<int>(hits.size()) < topK;
             ++i) {
            bool duplicate = false;
            for (std::size_t j = 0; j < hits.size(); ++j) {
                if (keyOf(hits[j]) == keyOf(recent[i])) {
                    duplicate = true;
                    break;
                }
            }
            if (!duplicate) {
                hits.push_back(recent[i]);
            }
        }
    }
    if (hits.empty() || tokenBudget <= 0) {
        return std::string();
    }
    std::vector<std::string> sure;
    std::vector<std::string> unsure;
    int used = 0;
    for (std::size_t i = 0; i < hits.size(); ++i) {
        const Fact& fact = hits[i];
        std::string line = "- " + fact.text;
        if (!fact.gameTime.empty()) {
            line += "（" + fact.gameTime;
            if (!fact.location.empty()) {
                line += "，" + fact.location;
            }
            line += "）";
        } else if (!fact.location.empty()) {
            line += "（" + fact.location + "）";
        }
        line += "【" + sourceLabel(fact.source) + "】";
        const int cost = estimateTokens(line);
        if (used + cost > tokenBudget) {
            break;
        }
        if (fact.source == "rumor" || fact.confidence < 0.6) {
            unsure.push_back(line);
        } else {
            sure.push_back(line);
        }
        used += cost;
    }
    std::ostringstream out;
    if (!sure.empty()) {
        out << "【你记得】\n";
        for (std::size_t i = 0; i < sure.size(); ++i) {
            out << sure[i] << "\n";
        }
    }
    if (!unsure.empty()) {
        if (!sure.empty()) {
            out << "\n";
        }
        out << "【不确定】\n";
        for (std::size_t i = 0; i < unsure.size(); ++i) {
            out << unsure[i] << "\n";
        }
        out << "不要用肯定、确凿的语气重复不确定的事。\n";
    }
    return out.str();
}

std::size_t MemoryFacts::size() const {
    return facts_.size();
}

bool MemoryFacts::containsKey(const std::string& key) const {
    for (std::size_t i = 0; i < facts_.size(); ++i) {
        if (keyOf(facts_[i]) == key) {
            return true;
        }
    }
    return false;
}

bool MemoryFacts::lastWriteFailed() const {
    return lastWriteFailed_;
}

void MemoryFacts::clear() {
    facts_.clear();
    flush();
}

const std::string& MemoryFacts::role() const {
    return role_;
}

const std::string& MemoryFacts::filePath() const {
    return filePath_;
}

std::string MemoryFacts::keyOf(const Fact& fact) {
    return trim(fact.subject) + "|" + trim(fact.predicate) + "|" + trim(fact.object);
}

std::string MemoryFacts::stripAttribution(const std::string& text) {
    std::string out = trim(text);
    if (!startsWith(out, "你听")) {
        return out;
    }
    const std::size_t marker = out.find("说：");
    if (marker == std::string::npos) {
        return out;
    }
    return trim(out.substr(marker + std::string("说：").size()));
}

std::string MemoryFacts::sourceLabel(const std::string& source) {
    if (source == "witnessed") {
        return "亲眼所见";
    }
    if (source == "rumor") {
        return "传闻";
    }
    if (source == "inferred") {
        return "推断";
    }
    return "听玩家说";
}

bool MemoryFacts::extractFromTurn(const std::string& userInput,
                                  const std::string& assistantReply,
                                  const std::string& gameTime,
                                  const std::string& location,
                                  int turn,
                                  std::vector<Fact>* facts) {
    if (facts == nullptr || trim(userInput).empty()) {
        return false;
    }
    const std::string user = trim(userInput);
    const std::string reply = trim(assistantReply);
    const std::size_t before = facts->size();

    auto add = [&](const std::string& subject, const std::string& predicate,
                   const std::string& object, const std::string& text,
                   const std::string& source, double confidence, double importance) {
        Fact fact;
        fact.subject = subject;
        fact.predicate = predicate;
        fact.object = object;
        fact.text = text;
        fact.source = source;
        fact.status = "active";
        fact.gameTime = gameTime;
        fact.location = location;
        fact.confidence = confidence;
        fact.importance = importance;
        fact.turn = turn;
        facts->push_back(fact);
    };

    // A rumor is not a fact the NPC witnessed. Keep the source explicit so the
    // prompt can hedge instead of turning hearsay into canon.
    if (containsAny(user, {"听说", "据说", "有人说", "传闻"})) {
        std::string object = extractAfter(user, "听说");
        if (object.empty()) {
            object = extractAfter(user, "据说");
        }
        if (object.empty()) {
            object = extractAfter(user, "有人说");
        }
        if (!object.empty()) {
            add("player", "knowledge", object, "玩家提到一个传闻：" + object + "。",
                "rumor", 0.4, 0.4);
        }
    }

    if (containsAny(user, {"我叫", "我的名字是"})) {
        std::string name = extractAfter(user, "我叫");
        if (name.empty()) {
            name = extractAfter(user, "我的名字是");
        }
        name = stripObjectPrefixes(name);
        if (!name.empty()) {
            add("player", "identity", name, "玩家自称叫" + name + "。", "heard", 0.95, 0.8);
        }
    }

    const bool negativeDebt = containsAny(user, {"没有欠", "不欠", "没欠"});
    bool hasDebt = false;
    if (!negativeDebt && containsAny(user, {"欠你", "欠了", "欠着"})) {
        std::string object = extractAfter(user, "欠你");
        if (object.empty()) {
            object = extractAfter(user, "欠了");
        }
        if (object.empty()) {
            object = extractAfter(user, "欠着");
        }
        object = stripObjectPrefixes(object);
        if (!object.empty()) {
            add("player", "debt", object, "玩家欠你" + object + "。", "heard", 0.9, 0.9);
            hasDebt = true;
        }
    }

    bool hasStored = false;
    if (containsAny(user, {"放你这", "放你这里", "留在你这", "寄放在你"})) {
        std::string object = extractBefore(user, "放你这");
        if (object.empty()) {
            object = extractBefore(user, "放你这里");
        }
        if (object.empty()) {
            object = extractBefore(user, "留在你这");
        }
        if (object.empty()) {
            object = extractBefore(user, "寄放在你");
        }
        object = stripObjectSuffixes(stripObjectPrefixes(object));
        if (!object.empty() && !isTemporalObject(object)) {
            add("player", "stored_item", object,
                "玩家把" + object + "留在你这里。", "witnessed", 0.95, 0.9);
            hasStored = true;
        }
    }

    if (!hasStored && containsAny(user, {"给你", "送你", "交给你", "递给你"})) {
        std::string object = extractBefore(user, "给你");
        if (object.empty()) {
            object = extractBefore(user, "送你");
        }
        if (object.empty()) {
            object = extractBefore(user, "交给你");
        }
        if (object.empty()) {
            object = extractBefore(user, "递给你");
        }
        object = stripObjectSuffixes(stripObjectPrefixes(object));
        if (!object.empty() && !isTemporalObject(object)) {
            add("player", "item", object, "玩家给了你" + object + "。", "witnessed", 0.95, 0.8);
        }
    }

    if (!hasDebt && containsAny(user, {"答应", "我会", "下次", "以后", "三天后", "来取", "还你"})) {
        std::string object = extractAfter(user, "答应");
        if (object.empty()) {
            object = extractAfter(user, "给你");
        }
        if (object.empty()) {
            object = takeFirstChars(user, 24);
        }
        add("player", "promise", object, "玩家承诺：" + user, "heard", 0.8, 0.7);
    }

    if (containsAny(user, {"救过你", "骗过你", "打过你", "帮过你"})) {
        std::string object = takeFirstChars(user, 24);
        add("player", "relation", object, "玩家提到：" + user, "heard", 0.7, 0.8);
    }

    // Acceptance/refusal changes confidence, not the underlying claim.
    if (!reply.empty()) {
        for (std::size_t i = before; i < facts->size(); ++i) {
            Fact& fact = (*facts)[i];
            if (fact.predicate == "item" || fact.predicate == "stored_item") {
                if (containsAny(reply, {"收下", "收好", "放心", "好剑", "留下"})) {
                    fact.confidence = std::min(1.0, fact.confidence + 0.05);
                } else if (containsAny(reply, {"不要", "不收", "拿回去", "拒绝"})) {
                    fact.status = "declined";
                }
            }
            if (fact.predicate == "debt" && containsAny(reply, {"记得", "记得的", "当然"})) {
                fact.confidence = std::min(1.0, fact.confidence + 0.05);
            }
        }
    }
    return facts->size() > before;
}

std::string MemoryFacts::sanitizeField(const std::string& text) {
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

std::string MemoryFacts::trim(const std::string& text) {
    const std::string space = " \t\r\n";
    const std::size_t start = text.find_first_not_of(space);
    if (start == std::string::npos) {
        return std::string();
    }
    const std::size_t end = text.find_last_not_of(space);
    return text.substr(start, end - start + 1);
}

bool MemoryFacts::containsAny(const std::string& text,
                              const std::vector<std::string>& needles) {
    for (std::size_t i = 0; i < needles.size(); ++i) {
        if (text.find(needles[i]) != std::string::npos) {
            return true;
        }
    }
    return false;
}

std::string MemoryFacts::extractAfter(const std::string& text,
                                      const std::string& marker,
                                      std::size_t maxChars) {
    const std::size_t pos = text.find(marker);
    if (pos == std::string::npos) {
        return std::string();
    }
    std::size_t start = pos + marker.size();
    while (start < text.size() && (text[start] == ' ' || text[start] == '\t')) {
        ++start;
    }
    const std::size_t end = findFirstOf(text, "，。！？；、,.!?; \t", start);
    std::string out = end == std::string::npos ? text.substr(start)
                                               : text.substr(start, end - start);
    out = trim(out);
    return takeFirstChars(out, maxChars);
}

std::string MemoryFacts::extractBefore(const std::string& text,
                                       const std::string& marker,
                                       std::size_t maxChars) {
    const std::size_t pos = text.find(marker);
    if (pos == std::string::npos || pos == 0) {
        return std::string();
    }
    std::string before = text.substr(0, pos);
    const std::size_t cut = findAfterLastOf(before, "，。！？；、,.!?;");
    if (cut != std::string::npos) {
        before = before.substr(cut);
    }
    std::string out = takeLastChars(before, maxChars);
    return trim(out);
}

std::string MemoryFacts::stripObjectPrefixes(const std::string& text) {
    std::string out = trim(text);
    bool changed = true;
    while (changed && !out.empty()) {
        changed = false;
        for (std::size_t i = 0; i < objectPrefixes().size(); ++i) {
            if (startsWith(out, objectPrefixes()[i])) {
                out = trim(out.substr(objectPrefixes()[i].size()));
                changed = true;
                break;
            }
        }
    }
    return out;
}

std::string MemoryFacts::stripObjectSuffixes(const std::string& text) {
    std::string out = trim(text);
    bool changed = true;
    while (changed && !out.empty()) {
        changed = false;
        for (std::size_t i = 0; i < objectSuffixes().size(); ++i) {
            if (endsWith(out, objectSuffixes()[i])) {
                out = trim(out.substr(0, out.size() - objectSuffixes()[i].size()));
                changed = true;
                break;
            }
        }
    }
    return out;
}

bool MemoryFacts::isTemporalObject(const std::string& text) {
    return containsAny(text, {"下次", "以后", "明天", "后天", "三天", "回头", "改天", "再"});
}

int MemoryFacts::estimateTokens(const std::string& text) {
    Tokenizer tokenizer;
    return static_cast<int>(tokenizer.tokenize(text).allTokens.size());
}
