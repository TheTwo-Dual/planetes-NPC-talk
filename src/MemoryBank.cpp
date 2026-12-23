#include "MemoryBank.h"

#include "AtomicFile.h"
#include "InputValidator.h"
#include "TextSimilarity.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <set>
#include <sstream>
#include <stdexcept>

namespace {

const std::set<std::string>& stopTokens() {
    static const std::set<std::string> kStop = {
        "的", "了", "吗", "呢", "啊", "吧", "着", "过", "和", "与", "或",
        "在", "是", "也", "就", "都", "很", "还", "又", "但", "而",
        "a", "an", "the", "is", "are", "to", "of", "and", "or"
    };
    return kStop;
}

bool isAsciiPunctuationOrSpace(unsigned char byte) {
    return byte < 0x80 && (std::ispunct(static_cast<unsigned char>(byte)) != 0 ||
                           std::isspace(static_cast<unsigned char>(byte)) != 0);
}

bool containsAlnumOrCjk(const std::string& token) {
    const std::vector<std::string> chars = Tokenizer::splitUtf8Chars(token);
    for (std::size_t i = 0; i < chars.size(); ++i) {
        const std::string& ch = chars[i];
        if (ch.empty()) {
            continue;
        }
        const unsigned char b0 = static_cast<unsigned char>(ch[0]);
        if (b0 < 0x80) {
            if (std::isalnum(b0) != 0) {
                return true;
            }
            continue;
        }
        if ((b0 & 0x80) != 0) {
            return true;
        }
    }
    return false;
}

std::string formatWeight(double weight) {
    std::ostringstream oss;
    oss.setf(std::ios::fixed);
    oss.precision(1);
    oss << weight;
    return oss.str();
}

}

MemoryBank::MemoryBank(const std::string& role, const std::string& directory)
    : role_(sanitizeRole(role)),
      directory_(directory.empty() ? std::string(".") : directory),
      facts_(sanitizeRole(role), directory.empty() ? std::string(".") : directory),
      relationships_(sanitizeRole(role),
                     directory.empty() ? std::string(".") : directory),
      currentSpeaker_("player"),
      currentTurn_(0),
      revision_(0),
      persistenceHealthy_(true),
      enableLlmSummary_(false),
      forgottenCount_(0) {
    if (role_.empty()) {
        throw std::invalid_argument("MemoryBank role must not be empty");
    }
    filePath_ = joinPath(directory_, roleFileName(role_));
}

MemoryBank::~MemoryBank() {
    flush();
    closeAppendStream();
}

bool MemoryBank::load() {
    closeAppendStream();
    persistenceHealthy_ = true;
    records_.clear();
    invertedIndex_.clear();
    hot_.clear();
    warm_.clear();
    cold_.clear();
    facts_.load();
    relationships_.load();
    loadSchedule();
    currentTurn_ = 0;
    lastObservedTurns_.clear();
    forgottenCount_ = 0;
    ++revision_;
    std::ifstream in(filePath_.c_str());
    if (in.is_open()) {
        std::string line;
        while (std::getline(in, line)) {
            const std::string cleaned = trim(line);
            if (edai::schema::isHeader(cleaned)) {
                const edai::schema::Header parsed =
                    edai::schema::parseHeader(cleaned);
                if (!edai::schema::accepts(parsed, edai::schema::kMemoryBankName,
                                           kSchemaVersion)) {
                    records_.clear();
                    persistenceHealthy_ = false;
                    return false;
                }
                continue;
            }
            if (cleaned.empty()) {
                continue;
            }
            indexRecord(cleaned);
        }
        if (records_.size() > kMaxRecords) {
            records_.erase(records_.begin(),
                           records_.begin() + static_cast<std::ptrdiff_t>(records_.size() - kMaxRecords));
            rebuildIndex();
            rewriteFile();
        }
    }
    const bool loadedHot = loadLayerFile(layerFilePath("hot"), &hot_);
    const bool loadedWarm = loadLayerFile(layerFilePath("warm"), &warm_);
    const bool loadedCold = loadLayerFile(layerFilePath("cold"), &cold_);
    const bool hasLayers = !hot_.empty() || !warm_.empty() || !cold_.empty();
    if (!hasLayers && !records_.empty()) {
        rebuildLayersFromRecords();
        rewriteLayerFiles();
        return true;
    }
    int maxTurn = 0;
    for (std::size_t i = 0; i < hot_.size(); ++i) {
        maxTurn = std::max(maxTurn, hot_[i].bornTurn);
    }
    for (std::size_t i = 0; i < warm_.size(); ++i) {
        maxTurn = std::max(maxTurn, warm_[i].bornTurn);
    }
    for (std::size_t i = 0; i < cold_.size(); ++i) {
        maxTurn = std::max(maxTurn, cold_[i].bornTurn);
    }
    currentTurn_ = std::max(maxTurn, static_cast<int>(records_.size()));
    return !records_.empty() || loadedHot || loadedWarm || loadedCold ||
           facts_.size() > 0 || relationships_.size() > 0 ||
           !schedule_.empty();
}

bool MemoryBank::flush() {
    bool ok = true;
    if (appendOut_.is_open()) {
        appendOut_.flush();
        if (!appendOut_) {
            ok = false;
        }
    }
    if (!rewriteFile()) {
        ok = false;
    }
    if (!rewriteLayerFiles()) {
        ok = false;
    }
    if (!facts_.flush()) {
        ok = false;
    }
    if (!relationships_.flush()) {
        ok = false;
    }
    if (!flushSchedule()) {
        ok = false;
    }
    persistenceHealthy_ = ok;
    return ok;
}

bool MemoryBank::switchRole(const std::string& role) {
    const std::string cleaned = sanitizeRole(role);
    if (cleaned.empty()) {
        return false;
    }
    flush();
    closeAppendStream();
    role_ = cleaned;
    filePath_ = joinPath(directory_, roleFileName(role_));
    facts_.switchRole(role_, directory_);
    relationships_.switchRole(role_, directory_);
    load();
    return true;
}

void MemoryBank::setCurrentSpeaker(const std::string& speakerId) {
    const std::string cleaned = sanitizeSpeakerId(speakerId);
    currentSpeaker_ = cleaned.empty() ? std::string("player") : cleaned;
}

void MemoryBank::setCurrentAppearance(const std::string& appearanceID) {
    currentAppearance_ = trim(appearanceID);
}

bool MemoryBank::appendMemory(const std::string& content) {
    return appendMemory(role_, content, std::string(), currentAppearance_);
}

bool MemoryBank::appendMemory(const std::string& role, const std::string& content) {
    return appendMemory(role, content, std::string(), currentAppearance_);
}

bool MemoryBank::appendMemory(const std::string& role, const std::string& content,
                              const std::string& emotion) {
    return appendMemory(role, content, emotion, currentAppearance_);
}

bool MemoryBank::appendMemory(const std::string& role, const std::string& content,
                              const std::string& emotion, const std::string& appearanceID) {
    const std::string cleaned = trim(content);
    if (cleaned.empty()) {
        return false;
    }
    const std::string cleanedRole = sanitizeSpeakerId(role);
    if (cleanedRole.empty()) {
        return false;
    }
    const std::string asciiRole = sanitizeRole(role);
    std::string speakerId = cleanedRole;
    std::string stored = cleaned;
    if (cleanedRole == "user") {
        speakerId = currentSpeaker_.empty() ? std::string("player") : currentSpeaker_;
        stored = speakerId + ": " + cleaned;
    } else if (cleanedRole == "assistant") {
        stored = "assistant: " + cleaned;
        speakerId = "assistant";
    } else if (cleanedRole == role_ || asciiRole == role_) {
        speakerId = role_;
    } else if (cleanedRole == currentSpeaker_) {
        stored = cleanedRole + ": " + cleaned;
        speakerId = cleanedRole;
    } else {
        return false;
    }
    const std::string appearance =
        trim(appearanceID).empty() ? currentAppearance_ : trim(appearanceID);
    const double weight = weightFromEmotion(emotion);
    return persistNewRecord(stored, weight, appearance, speakerId, "dialogue",
                            std::string(), std::string(), weight);
}

bool MemoryBank::appendEvent(const MemoryEvent& event) {
    const std::string text = trim(event.text);
    if (text.empty()) {
        return false;
    }
    std::string speaker = sanitizeSpeakerId(event.speakerId);
    if (speaker.empty()) {
        speaker = currentSpeaker_.empty() ? std::string("player") : currentSpeaker_;
    }
    const std::string appearance =
        trim(event.appearanceID).empty() ? currentAppearance_ : trim(event.appearanceID);
    const std::string eventType =
        trim(event.eventType).empty() ? std::string("event") : trim(event.eventType);
    double importance = event.importance;
    if (importance < 0.0) {
        importance = 0.5;
    } else if (importance > 1.0) {
        importance = 1.0;
    }
    return persistNewRecord(text, importance, appearance, speaker, eventType,
                            trim(event.location), trim(event.gameTime), importance);
}


bool MemoryBank::addFact(const MemoryFacts::Fact& fact) {
    const bool ok = facts_.addOrUpdate(fact);
    if (ok) {
        ++revision_;
    } else if (facts_.lastWriteFailed()) {
        persistenceHealthy_ = false;
    }
    return ok;
}

bool MemoryBank::markFactStatus(const std::string& subject, const std::string& predicate,
                                const std::string& object, const std::string& status) {
    const bool ok = facts_.markStatus(subject, predicate, object, status);
    if (ok) {
        ++revision_;
    } else if (facts_.lastWriteFailed()) {
        persistenceHealthy_ = false;
    }
    return ok;
}

std::vector<MemoryFacts::Fact> MemoryBank::searchFacts(const std::string& query, int topK,
                                                       bool activeOnly) const {
    return facts_.search(query, topK, activeOnly);
}

std::string MemoryBank::formatFacts(const std::string& query, int topK,
                                    int tokenBudget) const {
    return facts_.formatForPrompt(query, topK, tokenBudget);
}

bool MemoryBank::recordTurnFacts(const std::string& userInput,
                                 const std::string& assistantReply,
                                 const std::string& gameTime,
                                 const std::string& location) {
    const int turn = std::max(1, currentTurn_);
    bool changed = false;
    std::vector<MemoryFacts::Fact> extracted;
    if (MemoryFacts::extractFromTurn(userInput, assistantReply, gameTime, location,
                                     turn, &extracted)) {
        for (std::size_t i = 0; i < extracted.size(); ++i) {
            const bool written = facts_.addOrUpdate(extracted[i]);
            changed = written || changed;
            if (!written && facts_.lastWriteFailed()) {
                persistenceHealthy_ = false;
            }
        }
    }
    if (turn % 10 == 0) {
        const bool impression = writeImpression(turn);
        changed = impression || changed;
        if (!impression && facts_.lastWriteFailed()) {
            persistenceHealthy_ = false;
        }
    }
    if (changed) {
        ++revision_;
    }
    return changed;
}

RelationshipBook::Relation MemoryBank::relation(const std::string& target) const {
    return relationships_.get(target);
}

std::string MemoryBank::formatRelations(const std::string& target,
                                        int tokenBudget) const {
    return relationships_.formatForPrompt(target, tokenBudget);
}

bool MemoryBank::observePlayerTurn(const std::string& userInput) {
    return observeTurn("player", userInput);
}

bool MemoryBank::observeTurn(const std::string& target, const std::string& userInput) {
    const int turn = std::max(1, currentTurn_ + 1);
    const std::string key = trim(target).empty() ? std::string("player") : trim(target);
    const auto observed = lastObservedTurns_.find(key);
    if (observed != lastObservedTurns_.end() && turn <= observed->second) {
        return false;
    }
    const bool changed =
        relationships_.applyTurnFor(key, userInput, std::string(), turn);
    if (changed) {
        lastObservedTurns_[key] = turn;
        ++revision_;
    } else if (relationships_.lastWriteFailed()) {
        persistenceHealthy_ = false;
    }
    return changed;
}

bool MemoryBank::observeReply(const std::string& target,
                              const std::string& assistantReply) {
    if (trim(assistantReply).empty()) {
        return false;
    }
    const std::string key = trim(target).empty() ? std::string("player") : trim(target);
    const int turn = std::max(1, currentTurn_);
    const bool changed =
        relationships_.applyTurnFor(key, std::string(), assistantReply, turn);
    if (changed) {
        ++revision_;
    } else if (relationships_.lastWriteFailed()) {
        persistenceHealthy_ = false;
    }
    return changed;
}

bool MemoryBank::hearGossip(const MemoryFacts::Fact& input,
                            const std::string& from, double decay, int maxHops) {
    if (input.source != "rumor" || input.predicate != "knowledge") {
        return false;
    }
    const std::string speaker = trim(from);
    if (speaker.empty() || speaker == role_ || input.origin == role_ ||
        input.hops >= maxHops) {
        return false;
    }

    MemoryFacts::Fact fact = input;
    fact.subject = input.subject.empty() ? speaker : input.subject;
    fact.source = "rumor";
    fact.origin = input.origin.empty() ? speaker : input.origin;
    fact.heardFrom = speaker;
    fact.hops = input.hops + 1;
    fact.confidence = std::min(0.8, std::max(0.1, input.confidence * decay));
    fact.text = "你听" + speaker + "说：" +
                MemoryFacts::stripAttribution(input.text);
    fact.turn = std::max(1, currentTurn_);
    if (facts_.containsKey(MemoryFacts::keyOf(fact))) {
        return false;
    }

    MemoryEvent event;
    event.text = "听" + speaker + "说起：" + MemoryFacts::stripAttribution(input.text);
    event.speakerId = speaker;
    event.eventType = "overheard";
    event.gameTime = input.gameTime;
    event.location = input.location;
    event.importance = 0.35;
    const bool appended = appendEvent(event);
    fact.turn = std::max(1, currentTurn_);
    const bool stored = facts_.addOrUpdate(fact);
    if (appended || stored) {
        ++revision_;
    }
    return stored;
}

bool MemoryBank::recordRelationshipEvent(const std::string& target,
                                          const std::string& action,
                                          const std::string& detail,
                                          double importance) {
    const std::string who = trim(target);
    const std::string what = trim(action);
    if (who.empty() || what.empty()) {
        return false;
    }
    const int turn = std::max(1, currentTurn_ + 1);
    int trustDelta = 0;
    int debtDelta = 0;
    int grudgeDelta = 0;
    if (what == "help" || what == "gift" || what == "rescue") {
        trustDelta = 1;
    } else if (what == "betray" || what == "lie" || what == "threaten") {
        trustDelta = -2;
        grudgeDelta = 1;
    } else if (what == "apologize") {
        grudgeDelta = -1;
    } else if (what == "owe") {
        debtDelta = 1;
    } else if (what == "repay") {
        debtDelta = -1;
    }
    const std::string note = what + (detail.empty() ? std::string() : "：" + trim(detail));
    if (trustDelta != 0 || debtDelta != 0 || grudgeDelta != 0) {
        relationships_.adjust(who, trustDelta, debtDelta, grudgeDelta, note, turn);
    }

    const std::string description =
        "对" + who + "：" + note;
    MemoryEvent event;
    event.text = description;
    event.speakerId = role_;
    event.eventType = "relation";
    event.importance = importance;
    const bool appended = appendEvent(event);

    MemoryFacts::Fact fact;
    fact.subject = role_;
    fact.predicate = "relation_event";
    fact.object = who + ":" + what + ":" + std::to_string(turn);
    fact.text = description;
    fact.source = "witnessed";
    fact.confidence = 0.9;
    fact.importance = importance;
    fact.turn = std::max(1, currentTurn_);
    const bool stored = facts_.addOrUpdate(fact);
    if (appended || stored) {
        ++revision_;
    }
    return appended || stored;
}

bool MemoryBank::addSchedule(int dueTurn, const std::string& text,
                             const std::string& gameTime,
                             const std::string& location, double importance) {
    const std::string cleaned = trim(text);
    if (dueTurn <= 0 || cleaned.empty()) {
        return false;
    }
    ScheduleEntry entry;
    entry.dueTurn = dueTurn;
    entry.text = cleaned;
    entry.gameTime = trim(gameTime);
    entry.location = trim(location);
    entry.importance = std::min(1.0, std::max(0.0, importance));
    schedule_.push_back(entry);
    return flushSchedule();
}

std::vector<MemoryBank::MemoryEvent> MemoryBank::advanceSchedule(
    int turn, bool playerPresent) {
    std::vector<MemoryEvent> fired;
    for (std::size_t i = 0; i < schedule_.size(); ++i) {
        ScheduleEntry& entry = schedule_[i];
        if (entry.fired || entry.dueTurn > turn) {
            continue;
        }
        std::string text = entry.text;
        if (!playerPresent) {
            text += "（当时玩家不在场）";
        }
        if (!recordScheduleEvent(text, entry.gameTime, entry.location,
                                 entry.importance)) {
            continue;
        }
        entry.fired = true;
        MemoryEvent event;
        event.text = text;
        event.speakerId = role_;
        event.eventType = "schedule";
        event.gameTime = entry.gameTime;
        event.location = entry.location;
        event.importance = entry.importance;
        fired.push_back(event);
    }
    if (!fired.empty()) {
        flushSchedule();
        ++revision_;
    }
    return fired;
}

std::vector<MemoryBank::ScheduleEntry> MemoryBank::scheduleEntries() const {
    return schedule_;
}

bool MemoryBank::loadSchedule() {
    schedule_.clear();
    std::ifstream in(scheduleFilePath().c_str());
    if (!in.is_open()) {
        return false;
    }
    std::string line;
    while (std::getline(in, line)) {
        line = trim(line);
        if (edai::schema::isHeader(line)) {
            const edai::schema::Header parsed = edai::schema::parseHeader(line);
            if (!edai::schema::accepts(parsed, edai::schema::kScheduleName,
                                       edai::schema::kSchedule)) {
                schedule_.clear();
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
        if (parts.size() != 6) {
            continue;
        }
        ScheduleEntry entry;
        try {
            entry.dueTurn = std::stoi(parts[0]);
            entry.fired = std::stoi(parts[1]) != 0;
            entry.importance = std::stod(parts[2]);
        } catch (const std::exception&) {
            continue;
        }
        entry.gameTime = parts[3];
        entry.location = parts[4];
        entry.text = parts[5];
        if (entry.dueTurn > 0 && !entry.text.empty()) {
            schedule_.push_back(entry);
        }
    }
    return !schedule_.empty();
}

bool MemoryBank::flushSchedule() const {
    std::ostringstream out;
    out << edai::schema::header(edai::schema::kScheduleName,
                                edai::schema::kSchedule)
        << "\n";
    for (std::size_t i = 0; i < schedule_.size(); ++i) {
        const ScheduleEntry& entry = schedule_[i];
        out << entry.dueTurn << "|"
            << (entry.fired ? 1 : 0) << "|"
            << formatWeight(entry.importance) << "|"
            << sanitizeField(entry.gameTime) << "|"
            << sanitizeField(entry.location) << "|"
            << sanitizeField(entry.text) << "\n";
    }
    return edai::atomicWriteFile(scheduleFilePath(), out.str());
}

std::string MemoryBank::scheduleFilePath() const {
    return joinPath(directory_, "schedule_" + role_ + ".txt");
}

bool MemoryBank::recordScheduleEvent(const std::string& text,
                                     const std::string& gameTime,
                                     const std::string& location,
                                     double importance) {
    MemoryEvent event;
    event.text = text;
    event.speakerId = role_;
    event.eventType = "schedule";
    event.gameTime = gameTime;
    event.location = location;
    event.importance = importance;
    return appendEvent(event);
}

bool MemoryBank::recordOverheard(const std::string& speakerId,
                                 const std::string& text,
                                 const std::string& topic,
                                 const std::string& gameTime,
                                 const std::string& location,
                                 double confidence) {
    const std::string speaker = trim(speakerId).empty() ? "someone" : trim(speakerId);
    MemoryEvent event;
    event.text = "旁听到 " + speaker + ": " + text;
    event.speakerId = speaker;
    event.eventType = "overheard";
    event.gameTime = gameTime;
    event.location = location;
    event.importance = 0.35;
    const bool appended = appendEvent(event);

    MemoryFacts::Fact fact;
    fact.subject = speaker;
    fact.predicate = "knowledge";
    fact.object = trim(topic).empty() ? text : topic;
    fact.text = "你听" + speaker + "说：" + text;
    fact.source = "rumor";
    fact.confidence = std::min(0.8, std::max(0.1, confidence));
    fact.importance = 0.45;
    fact.turn = std::max(1, currentTurn_);
    fact.gameTime = gameTime;
    fact.location = location;
    fact.origin = speaker;
    fact.heardFrom = speaker;
    fact.hops = 1;
    const bool stored = facts_.addOrUpdate(fact);
    if (appended || stored) {
        ++revision_;
    }
    return appended || stored;
}

bool MemoryBank::writeImpression(int turn) {
    const RelationshipBook::Relation relation = relationships_.get("player");
    std::string text = "这个旅人";
    if (relation.trust > 0) {
        text += "让我觉得可以信任";
    } else if (relation.trust < 0) {
        text += "让我觉得不太可信";
    } else {
        text += "我还看不透";
    }
    if (relation.debt > 0) {
        text += "，还欠着我人情";
    }
    if (relation.grudge > 0) {
        text += "，我们之间有过节";
    }
    const std::vector<MemoryFacts::Fact> active = facts_.search("", 16, true);
    for (std::size_t i = 0; i < active.size(); ++i) {
        if (active[i].predicate == "debt") {
            text += "，而且还有债务未清";
            break;
        }
    }
    text += "。";

    MemoryFacts::Fact impression;
    impression.subject = "npc";
    impression.predicate = "impression";
    impression.object = "player";
    impression.text = text;
    impression.source = "inferred";
    impression.confidence = 0.7;
    impression.importance = 0.6;
    impression.turn = turn;
    return facts_.addOrUpdate(impression);
}

std::vector<MemoryBank::Hit> MemoryBank::search(const std::string& query, int topK) const {
    std::vector<Hit> hits;
    if (topK <= 0 || query.empty()) {
        return hits;
    }

    // Rank all layers together. Layer priority is a boost, not a hard filter:
    // an old but strongly matching memory can still beat a recent weak match.
    const int perLayer = std::max(topK * 2, topK);
    auto collect = [&](const std::vector<LayerRecord>& records, Layer layer) {
        const std::vector<Hit> layerHits = searchLayer(records, query, perLayer, layer);
        const double layerBoost =
            layer == Layer::Hot ? 15.0 : (layer == Layer::Warm ? 7.5 : 0.0);
        for (std::size_t i = 0; i < layerHits.size(); ++i) {
            Hit hit = layerHits[i];
            hit.hybridScore = hit.hybridScore * 100.0 + layerBoost +
                              hit.emotionalWeight * 5.0 +
                              hit.importance * 5.0;
            if (!hit.matchReason.empty()) {
                hit.matchReason += "; layer=" + layerLabel(layer);
            }
            hits.push_back(hit);
        }
    };
    collect(hot_, Layer::Hot);
    collect(warm_, Layer::Warm);
    collect(cold_, Layer::Cold);

    if (!hits.empty()) {
        std::sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) {
            if (a.hybridScore != b.hybridScore) {
                return a.hybridScore > b.hybridScore;
            }
            if (a.score != b.score) {
                return a.score > b.score;
            }
            const int aLayer = a.layer == Layer::Hot ? 0 : (a.layer == Layer::Warm ? 1 : 2);
            const int bLayer = b.layer == Layer::Hot ? 0 : (b.layer == Layer::Warm ? 1 : 2);
            if (aLayer != bLayer) {
                return aLayer < bLayer;
            }
            return a.text < b.text;
        });
        if (static_cast<int>(hits.size()) > topK) {
            hits.resize(static_cast<std::size_t>(topK));
        }
        return hits;
    }

    if (hot_.empty() && warm_.empty() && cold_.empty()) {
        if (topK <= 0 || query.empty() || records_.empty()) {
            return hits;
        }
        const std::vector<std::string> tokens = extractIndexTokens(query);
        if (tokens.empty()) {
            return hits;
        }
        std::map<int, int> scores;
        for (std::size_t i = 0; i < tokens.size(); ++i) {
            std::map<std::string, std::vector<int> >::const_iterator it =
                invertedIndex_.find(tokens[i]);
            if (it == invertedIndex_.end()) {
                continue;
            }
            const int weight = tokenWeight(tokens[i]);
            for (std::size_t j = 0; j < it->second.size(); ++j) {
                const int recordId = it->second[j];
                const Record& rec = records_[static_cast<std::size_t>(recordId)];
                std::map<std::string, int>::const_iterator freqIt = rec.termFreq.find(tokens[i]);
                const int tf = (freqIt == rec.termFreq.end()) ? 1 : freqIt->second;
                scores[recordId] += tf * weight;
            }
        }
        std::vector<std::pair<int, int> > ranked;
        for (std::map<int, int>::const_iterator it = scores.begin(); it != scores.end(); ++it) {
            if (it->second > 0) {
                ranked.push_back(std::make_pair(it->second, it->first));
            }
        }
        std::sort(ranked.begin(), ranked.end(),
                  [](const std::pair<int, int>& a, const std::pair<int, int>& b) {
                      if (a.first != b.first) {
                          return a.first > b.first;
                      }
                      return a.second < b.second;
                  });
        const int limit = std::min(topK, static_cast<int>(ranked.size()));
        hits.reserve(static_cast<std::size_t>(limit));
        for (int i = 0; i < limit; ++i) {
            Hit hit;
            const Record& rec = records_[static_cast<std::size_t>(ranked[static_cast<std::size_t>(i)].second)];
            hit.text = rec.text;
            hit.role = role_;
            hit.score = ranked[static_cast<std::size_t>(i)].first;
            hit.layer = Layer::Hot;
            hit.layerLabel = layerLabel(Layer::Hot);
            hit.emotionalWeight = 0.2;
            hit.hybridScore = static_cast<double>(hit.score);
            hit.keywordScore = static_cast<double>(hit.score);
            hit.matchReason = "legacy-keyword";
            hits.push_back(hit);
        }
    }
    return hits;
}

std::vector<MemoryBank::Hit> MemoryBank::searchWarm(const std::string& query, int topK) const {
    return searchLayer(warm_, query, topK, Layer::Warm);
}

std::vector<MemoryBank::Hit> MemoryBank::searchCold(const std::string& query, int topK) const {
    return searchLayer(cold_, query, topK, Layer::Cold);
}

std::string MemoryBank::formatHits(const std::vector<Hit>& hits) const {
    if (hits.empty()) {
        return std::string();
    }
    std::ostringstream oss;
    oss << "【角色记忆】";
    std::string hotPart;
    std::string warmPart;
    std::string coldPart;
    for (std::size_t i = 0; i < hits.size(); ++i) {
        std::string* dest = &hotPart;
        if (hits[i].layer == Layer::Warm) {
            dest = &warmPart;
        } else if (hits[i].layer == Layer::Cold) {
            dest = &coldPart;
        }
        if (!dest->empty()) {
            *dest += "；";
        }
        *dest += certaintyPrefix(hits[i].layer);
        if (hits[i].layer == Layer::Cold) {
            *dest += compressColdSnippet(hits[i].text);
        } else {
            *dest += hits[i].text;
        }
    }
    bool wrote = false;
    if (!hotPart.empty()) {
        oss << "【最近发生】" << hotPart;
        wrote = true;
    }
    if (!warmPart.empty()) {
        if (wrote) {
            oss << " ";
        }
        oss << "【之前的印象】" << warmPart;
        wrote = true;
    }
    if (!coldPart.empty()) {
        if (wrote) {
            oss << " ";
        }
        oss << "【模糊的记忆】" << coldPart;
    }
    return oss.str();
}

std::string MemoryBank::formatHierarchy() const {
    return buildPromptInjection(std::string(), 512, false, currentAppearance_).text;
}

std::string MemoryBank::formatColdRecall(const std::string& query) const {
    return buildPromptInjection(query, 512, true, currentAppearance_).text;
}

std::string MemoryBank::formatLayerDump(Layer layer) const {
    const std::vector<LayerRecord>* records = &hot_;
    const char* title = "热记忆";
    if (layer == Layer::Warm) {
        records = &warm_;
        title = "温记忆";
    } else if (layer == Layer::Cold) {
        records = &cold_;
        title = "冷记忆";
    }
    std::ostringstream oss;
    oss << title << " " << records->size() << " 条";
    for (std::size_t i = 0; i < records->size(); ++i) {
        oss << "\n[" << i << "] w=" << formatWeight((*records)[i].emotionalWeight)
            << " turn=" << (*records)[i].bornTurn
            << " face=" << (*records)[i].appearanceID
            << " who=" << (*records)[i].speakerId
            << " type=" << (*records)[i].eventType
            << " loc=" << (*records)[i].location
            << " time=" << (*records)[i].gameTime
            << " imp=" << formatWeight((*records)[i].importance)
            << " " << (*records)[i].text;
    }
    return oss.str();
}

bool MemoryBank::compress() {
    const bool changed = compressLayers();
    rewriteLayerFiles();
    if (changed) {
        ++revision_;
    }
    return changed;
}

void MemoryBank::setForgettingPolicy(const ForgettingPolicy& policy) {
    forgettingPolicy_ = policy;
    if (forgettingPolicy_.coldCapacity == 0) {
        forgettingPolicy_.coldCapacity = 1;
    }
    forgettingPolicy_.lowImportanceThreshold =
        std::max(0.0, std::min(1.0, forgettingPolicy_.lowImportanceThreshold));
    forgettingPolicy_.importanceWeight =
        std::max(0.0, forgettingPolicy_.importanceWeight);
    forgettingPolicy_.emotionalWeight =
        std::max(0.0, forgettingPolicy_.emotionalWeight);
    forgettingPolicy_.recencyWeight =
        std::max(0.0, forgettingPolicy_.recencyWeight);
}

const MemoryBank::ForgettingPolicy& MemoryBank::forgettingPolicy() const {
    return forgettingPolicy_;
}

std::size_t MemoryBank::forgottenCount() const {
    return forgottenCount_;
}

double MemoryBank::coldImportance(std::size_t index) const {
    if (index >= cold_.size()) {
        return 0.0;
    }
    return cold_[index].importance;
}

double MemoryBank::coldRetentionScore(std::size_t index) const {
    if (index >= cold_.size()) {
        return 0.0;
    }
    return retentionScore(cold_[index]);
}

void MemoryBank::setEnableLlmSummary(bool enable) {
    enableLlmSummary_ = enable;
}

void MemoryBank::setWarmSummarizer(std::function<std::string(const std::string&)> summarizer) {
    warmSummarizer_ = std::move(summarizer);
}

void MemoryBank::setColdSummarizer(std::function<std::string(const std::string&)> summarizer) {
    coldSummarizer_ = std::move(summarizer);
}

bool MemoryBank::enableLlmSummary() const {
    return enableLlmSummary_;
}

const std::string& MemoryBank::role() const {
    return role_;
}

const std::string& MemoryBank::filePath() const {
    return filePath_;
}

const std::string& MemoryBank::currentSpeaker() const {
    return currentSpeaker_;
}

const std::string& MemoryBank::currentAppearance() const {
    return currentAppearance_;
}

MemoryBank::PromptInjection MemoryBank::buildPromptInjection(
    const std::string& query, int nCtx, bool includeCold) const {
    return buildPromptInjection(query, nCtx, includeCold, currentAppearance_);
}

MemoryBank::PromptInjection MemoryBank::buildPromptInjection(
    const std::string& query, int nCtx, bool includeCold,
    const std::string& currentAppearanceID) const {
    InjectionBudget budget;
    const int ctx = nCtx > 0 ? nCtx : 512;
    budget.tokens = static_cast<int>(ctx * 0.3);
    budget.includeCold = includeCold;
    budget.appearanceID = currentAppearanceID;
    return buildPromptInjection(query, budget);
}

MemoryBank::PromptInjection MemoryBank::buildPromptInjection(
    const std::string& query, const InjectionBudget& budget) const {
    PromptInjection injection;
    injection.tokens = 0;
    injection.hasHot = false;
    injection.hasWarm = false;
    injection.hasCold = false;
    injection.mistakenIdentity = false;

    int remaining = budget.tokens > 0 ? budget.tokens : 1;

    std::vector<Hit> warmHits;
    std::vector<Hit> hotHits;
    if (!query.empty()) {
        warmHits = searchWarm(query, kWarmHitMax);
        hotHits = searchLayer(hot_, query, 1, Layer::Hot);
    }

    // Cold memory is normally explicit (search_memory tool), but when neither
    // hot nor warm has a strong lexical or vector match, let the strongest cold
    // memory surface as a low-confidence impression instead of losing it forever.
    const int kStrongMatchScore = 2;
    const double kStrongSemanticScore = 0.45;
    const bool weakHot =
        hotHits.empty() ||
        (hotHits[0].score < kStrongMatchScore &&
         hotHits[0].semanticScore < kStrongSemanticScore);
    const bool weakWarm =
        warmHits.empty() ||
        (warmHits[0].score < kStrongMatchScore &&
         warmHits[0].semanticScore < kStrongSemanticScore);
    bool includeCold = budget.includeCold;
    if (!includeCold && !query.empty() && weakHot && weakWarm) {
        includeCold = true;
    }

    std::vector<std::string> coldLines;
    bool mistaken = false;
    if (includeCold && !query.empty()) {
        const std::vector<Hit> coldHits = searchCold(query, 1);
        if (!coldHits.empty()) {
            const std::string snippet = compressColdSnippet(coldHits[0].text);
            const std::string line = certaintyPrefix(Layer::Cold) + snippet;
            if (estimateTokens(line) <= kColdTokenBudget) {
                coldLines.push_back(line);
                if (appearancesNear(budget.appearanceID, coldHits[0].appearanceID)) {
                    mistaken = true;
                }
            }
        }
    }

    std::vector<std::string> warmLines;
    int warmContent = 0;
    for (std::size_t i = 0; i < warmHits.size(); ++i) {
        const std::string line = certaintyPrefix(Layer::Warm) + warmHits[i].text;
        const int cost = estimateTokens(line);
        if (warmContent + cost > kWarmTokenBudget) {
            break;
        }
        warmLines.push_back(line);
        warmContent += cost;
    }

    auto sectionCost = [](const char* label, const std::vector<std::string>& lines) {
        if (lines.empty()) {
            return 0;
        }
        std::string text = label;
        for (std::size_t i = 0; i < lines.size(); ++i) {
            if (i > 0) {
                text += "；";
            }
            text += lines[i];
        }
        return estimateTokens(text);
    };

    const std::string mistakenLine =
        "你看着面前的人，觉得面容有些熟悉，但不敢确认，你似乎把他认成了另一个人。";
    const std::string coldWarn = "不要用肯定、确凿的语气重复这些模糊印象。";

    auto packedCost = [&](const std::vector<std::string>& hotLines,
                          const std::vector<std::string>& warmPacked,
                          const std::vector<std::string>& coldPacked,
                          bool withMistaken) {
        int total = 0;
        total += sectionCost("【最近发生】", hotLines);
        total += sectionCost("【之前的印象】", warmPacked);
        total += sectionCost("【模糊的记忆】", coldPacked);
        if (!coldPacked.empty()) {
            total += estimateTokens(coldWarn);
        }
        if (withMistaken && !coldPacked.empty()) {
            total += estimateTokens(mistakenLine);
        }
        return total;
    };

    std::vector<std::string> keptCold = coldLines;
    std::vector<std::string> keptWarm = warmLines;
    while (packedCost(std::vector<std::string>(), keptWarm, keptCold, mistaken) > remaining) {
        if (!keptCold.empty()) {
            keptCold.clear();
            continue;
        }
        if (!keptWarm.empty()) {
            keptWarm.pop_back();
            continue;
        }
        break;
    }

    std::vector<std::string> hotNewest;
    int hotContent = 0;
    for (std::size_t n = hot_.size(); n > 0; --n) {
        const std::string line = certaintyPrefix(Layer::Hot) + hot_[n - 1].text;
        const int cost = estimateTokens(line);
        if (hotContent + cost > kHotTokenBudget) {
            break;
        }
        std::vector<std::string> trial = hotNewest;
        trial.insert(trial.begin(), line);
        if (packedCost(trial, keptWarm, keptCold, mistaken) > remaining) {
            break;
        }
        hotNewest.swap(trial);
        hotContent += cost;
    }
    std::vector<std::string> hotLines = hotNewest;

    while (packedCost(hotLines, keptWarm, keptCold, mistaken) > remaining) {
        if (!keptCold.empty()) {
            keptCold.clear();
            continue;
        }
        if (!keptWarm.empty()) {
            keptWarm.pop_back();
            continue;
        }
        if (!hotLines.empty()) {
            hotLines.erase(hotLines.begin());
            continue;
        }
        break;
    }
    coldLines.swap(keptCold);
    warmLines.swap(keptWarm);
    if (coldLines.empty()) {
        mistaken = false;
    }

    std::ostringstream oss;
    bool wrote = false;
    if (!hotLines.empty()) {
        oss << "【最近发生】";
        for (std::size_t i = 0; i < hotLines.size(); ++i) {
            if (i > 0) {
                oss << "；";
            }
            oss << hotLines[i];
        }
        wrote = true;
        injection.hasHot = true;
    }
    if (!warmLines.empty()) {
        if (wrote) {
            oss << "\n";
        }
        oss << "【之前的印象】";
        for (std::size_t i = 0; i < warmLines.size(); ++i) {
            if (i > 0) {
                oss << "；";
            }
            oss << warmLines[i];
        }
        wrote = true;
        injection.hasWarm = true;
    }
    if (!coldLines.empty()) {
        if (wrote) {
            oss << "\n";
        }
        oss << "【模糊的记忆】";
        for (std::size_t i = 0; i < coldLines.size(); ++i) {
            if (i > 0) {
                oss << "；";
            }
            oss << coldLines[i];
        }
        oss << "\n不要用肯定、确凿的语气重复这些模糊印象。";
        wrote = true;
        injection.hasCold = true;
    }
    if (mistaken) {
        if (wrote) {
            oss << "\n";
        }
        oss << "你看着面前的人，觉得面容有些熟悉，但不敢确认，你似乎把他认成了另一个人。";
        injection.mistakenIdentity = true;
    }
    injection.text = oss.str();
    injection.tokens = estimateTokens(injection.text);
    return injection;
}

std::size_t MemoryBank::size() const {
    return records_.size();
}

std::uint64_t MemoryBank::revision() const {
    return revision_;
}

bool MemoryBank::persistenceHealthy() const {
    return persistenceHealthy_ && !facts_.lastWriteFailed() &&
           !relationships_.lastWriteFailed();
}

std::size_t MemoryBank::hotSize() const {
    return hot_.size();
}

std::size_t MemoryBank::warmSize() const {
    return warm_.size();
}

std::size_t MemoryBank::coldSize() const {
    return cold_.size();
}

void MemoryBank::clear() {
    closeAppendStream();
    records_.clear();
    invertedIndex_.clear();
    hot_.clear();
    warm_.clear();
    cold_.clear();
    facts_.clear();
    relationships_.clear();
    schedule_.clear();
    flushSchedule();
    currentTurn_ = 0;
    lastObservedTurns_.clear();
    forgottenCount_ = 0;
    ++revision_;
    rewriteFile();
    rewriteLayerFiles();
}

std::string MemoryBank::recordText(std::size_t index) const {
    if (index >= records_.size()) {
        return std::string();
    }
    return records_[index].text;
}

std::string MemoryBank::hotText(std::size_t index) const {
    if (index >= hot_.size()) {
        return std::string();
    }
    return hot_[index].text;
}

std::string MemoryBank::hotAppearance(std::size_t index) const {
    if (index >= hot_.size()) {
        return std::string();
    }
    return hot_[index].appearanceID;
}

std::string MemoryBank::coldAppearance(std::size_t index) const {
    if (index >= cold_.size()) {
        return std::string();
    }
    return cold_[index].appearanceID;
}

std::string MemoryBank::warmText(std::size_t index) const {
    if (index >= warm_.size()) {
        return std::string();
    }
    return warm_[index].text;
}

std::string MemoryBank::coldText(std::size_t index) const {
    if (index >= cold_.size()) {
        return std::string();
    }
    return cold_[index].text;
}

double MemoryBank::hotWeight(std::size_t index) const {
    if (index >= hot_.size()) {
        return 0.0;
    }
    return hot_[index].emotionalWeight;
}

int MemoryBank::currentTurn() const {
    return currentTurn_;
}

MemoryBank::ToolCall MemoryBank::parseSearchMemory(const std::string& text) {
    ToolCall call;
    call.found = false;
    if (text.empty()) {
        return call;
    }
    const std::size_t actionPos = text.find("\"action\"");
    if (actionPos == std::string::npos) {
        return call;
    }
    const std::string action = extractQuoted(text, actionPos);
    if (action != "search_memory") {
        return call;
    }
    const std::size_t queryPos = text.find("\"query\"", actionPos);
    if (queryPos == std::string::npos) {
        return call;
    }
    const std::string query = extractQuoted(text, queryPos);
    if (query.empty()) {
        return call;
    }
    call.found = true;
    call.action = action;
    call.query = query;
    return call;
}

std::string MemoryBank::sanitizeRole(const std::string& role) {
    std::string out;
    out.reserve(role.size());
    for (std::size_t i = 0; i < role.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(role[i]);
        if (std::isalnum(c) != 0 || c == '_' || c == '-') {
            out.push_back(static_cast<char>(std::tolower(c)));
        }
    }
    return out;
}

std::string MemoryBank::sanitizeSpeakerId(const std::string& id) {
    const std::string cleaned = trim(id);
    std::string out;
    out.reserve(cleaned.size());
    for (std::size_t i = 0; i < cleaned.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(cleaned[i]);
        if (c == '|' || c == '\n' || c == '\r' || c == '\t') {
            out.push_back(' ');
        } else if (c < 0x80) {
            out.push_back(static_cast<char>(std::tolower(c)));
        } else {
            out.push_back(static_cast<char>(c));
        }
    }
    return trim(out);
}

std::string MemoryBank::roleFromPersona(const std::string& displayName,
                                        const std::string& configPath) {
    std::string role = sanitizeRole(displayName);
    if (!role.empty()) {
        return role;
    }

    std::string fileName = configPath;
    const std::size_t slash = fileName.find_last_of("/\\");
    if (slash != std::string::npos) {
        fileName = fileName.substr(slash + 1);
    }
    const std::size_t dot = fileName.find_last_of('.');
    if (dot != std::string::npos) {
        fileName = fileName.substr(0, dot);
    }
    role = sanitizeRole(fileName);
    if (!role.empty()) {
        return role;
    }

    const std::string seed = displayName + "|" + configPath;
    std::uint64_t hash = 1469598103934665603ULL;
    for (std::size_t i = 0; i < seed.size(); ++i) {
        hash ^= static_cast<unsigned char>(seed[i]);
        hash *= 1099511628211ULL;
    }
    std::ostringstream oss;
    oss << "npc_" << std::hex << hash;
    return oss.str();
}

std::string MemoryBank::roleFileName(const std::string& role) {
    return "memory_bank_" + sanitizeRole(role) + ".txt";
}

double MemoryBank::weightFromEmotion(const std::string& emotion) {
    if (emotion == "恐惧") {
        return 0.9;
    }
    if (emotion == "愉悦" || emotion == "高兴" || emotion == "愤怒") {
        return 0.8;
    }
    if (emotion == "悲伤" || emotion == "担忧" || emotion == "忧虑" ||
        emotion == "沉重") {
        return 0.6;
    }
    return 0.2;
}

std::string MemoryBank::layerLabel(Layer layer) {
    if (layer == Layer::Warm) {
        return "温";
    }
    if (layer == Layer::Cold) {
        return "冷";
    }
    return "热";
}

std::string MemoryBank::certaintyPrefix(Layer layer) {
    if (layer == Layer::Warm) {
        return "隐约记得：";
    }
    if (layer == Layer::Cold) {
        return "模糊印象：";
    }
    return "记得：";
}

int MemoryBank::estimateTokens(const std::string& text) {
    const std::vector<std::string> chars = Tokenizer::splitUtf8Chars(text);
    int tokens = 0;
    for (std::size_t i = 0; i < chars.size(); ++i) {
        if (chars[i].empty()) {
            continue;
        }
        const unsigned char b0 = static_cast<unsigned char>(chars[i][0]);
        if (b0 < 0x80) {
            if (std::isspace(b0) != 0) {
                continue;
            }
            tokens += 1;
        } else {
            tokens += 2;
        }
    }
    if (tokens < 1 && !text.empty()) {
        return 1;
    }
    return tokens;
}

int MemoryBank::appearanceDistance(const std::string& left, const std::string& right) {
    if (left.empty() || right.empty()) {
        return 1000;
    }
    bool leftOk = false;
    bool rightOk = false;
    const int leftN = parseLeadingInt(left, &leftOk);
    const int rightN = parseLeadingInt(right, &rightOk);
    if (leftOk && rightOk) {
        return leftN > rightN ? leftN - rightN : rightN - leftN;
    }
    if (left == right) {
        return 0;
    }
    std::size_t same = 0;
    const std::size_t n = std::min(left.size(), right.size());
    for (std::size_t i = 0; i < n; ++i) {
        if (left[i] == right[i]) {
            ++same;
        }
    }
    const std::size_t longer = std::max(left.size(), right.size());
    if (longer == 0) {
        return 1000;
    }
    return static_cast<int>(longer - same);
}

bool MemoryBank::appearancesNear(const std::string& left, const std::string& right) {
    if (left.empty() || right.empty() || left == right) {
        return false;
    }
    return appearanceDistance(left, right) <= kAppearanceNearMax &&
           appearanceDistance(left, right) > 0;
}

std::string MemoryBank::compressColdSnippet(const std::string& text) {
    std::string body = text;
    const std::size_t colon = body.find(": ");
    if (colon != std::string::npos && colon < 24) {
        body = body.substr(colon + 2);
    }
    return truncateUtf8(body, static_cast<std::size_t>(kColdCharLimit));
}

void MemoryBank::rebuildIndex() {
    invertedIndex_.clear();
    for (std::size_t i = 0; i < records_.size(); ++i) {
        const Record& rec = records_[i];
        for (std::map<std::string, int>::const_iterator it = rec.termFreq.begin();
             it != rec.termFreq.end(); ++it) {
            std::vector<int>& posting = invertedIndex_[it->first];
            const int recordId = static_cast<int>(i);
            if (posting.empty() || posting.back() != recordId) {
                posting.push_back(recordId);
            }
        }
    }
}

bool MemoryBank::rewriteFile() const {
    closeAppendStream();
    std::string content =
        edai::schema::header(edai::schema::kMemoryBankName, kSchemaVersion) + "\n";
    for (std::size_t i = 0; i < records_.size(); ++i) {
        content += records_[i].text;
        content += "\n";
    }
    return edai::atomicWriteFile(filePath_, content);
}

bool MemoryBank::openAppendStream() {
    if (appendOut_.is_open()) {
        return true;
    }
    appendOut_.open(filePath_.c_str(), std::ios::app);
    return appendOut_.is_open();
}

void MemoryBank::closeAppendStream() const {
    if (appendOut_.is_open()) {
        appendOut_.flush();
        appendOut_.close();
    }
}

bool MemoryBank::persistNewRecord(const std::string& text, double weight,
                                 const std::string& appearanceID,
                                 const std::string& speakerId,
                                 const std::string& eventType,
                                 const std::string& location,
                                 const std::string& gameTime,
                                 double importance) {
    const std::string storedText = sanitizeField(text);
    if (storedText.empty()) {
        return false;
    }
    if (importance < 0.0) {
        importance = weight;
    }
    const std::vector<Record> beforeRecords = records_;
    indexRecord(storedText);
    if (records_.size() > kMaxRecords) {
        const std::size_t drop = records_.size() - kMaxRecords;
        records_.erase(records_.begin(),
                       records_.begin() + static_cast<std::ptrdiff_t>(drop));
        rebuildIndex();
    }
    if (!rewriteFile()) {
        records_ = beforeRecords;
        rebuildIndex();
        persistenceHealthy_ = false;
        return false;
    }
    addToHot(storedText, weight, appearanceID, speakerId, eventType, location,
             gameTime, importance);
    compressLayers();
    ++revision_;
    persistenceHealthy_ = rewriteLayerFiles();
    return persistenceHealthy_;
}

void MemoryBank::addToHot(const std::string& text, double weight,
                         const std::string& appearanceID,
                         const std::string& speakerId,
                         const std::string& eventType,
                         const std::string& location,
                         const std::string& gameTime,
                         double importance) {
    ++currentTurn_;
    LayerRecord rec;
    rec.text = text;
    rec.emotionalWeight = weight;
    rec.bornTurn = currentTurn_;
    rec.appearanceID = appearanceID;
    rec.speakerId = speakerId.empty() ? speakerFromText(text) : speakerId;
    rec.eventType = eventType.empty() ? std::string("dialogue") : eventType;
    rec.location = location;
    rec.gameTime = gameTime;
    rec.importance = importance < 0.0 ? weight : importance;
    fillTermFreq(&rec);
    hot_.push_back(rec);
}

bool MemoryBank::compressLayers() {
    bool changed = false;
    std::vector<LayerRecord> keptHot;
    keptHot.reserve(hot_.size());
    for (std::size_t i = 0; i < hot_.size(); ++i) {
        const LayerRecord& rec = hot_[i];
        const int age = currentTurn_ - rec.bornTurn;
        if (age < retentionWindow(std::max(rec.emotionalWeight, rec.importance))) {
            keptHot.push_back(rec);
            continue;
        }
        if (rec.importance < forgettingPolicy_.lowImportanceThreshold) {
            LayerRecord cold = rec;
            const std::vector<LayerRecord> single(1, rec);
            cold.text = sanitizeField(applyColdSummary(single));
            cold.eventType = "summary";
            fillTermFreq(&cold);
            cold_.push_back(cold);
            changed = true;
            continue;
        }
        LayerRecord warm = rec;
        warm.text = sanitizeField(applyWarmSummary(rec.text));
        fillTermFreq(&warm);
        warm_.push_back(warm);
        changed = true;
    }
    if (changed) {
        hot_.swap(keptHot);
    }
    if (warm_.size() > kWarmMax) {
        const std::size_t overflow = warm_.size() - kWarmMax;
        std::vector<LayerRecord> packed(warm_.begin(),
                                        warm_.begin() + static_cast<std::ptrdiff_t>(overflow));
        LayerRecord cold;
        cold.text = sanitizeField(applyColdSummary(packed));
        cold.emotionalWeight = packed.front().emotionalWeight;
        cold.bornTurn = packed.front().bornTurn;
        cold.appearanceID = packed.front().appearanceID;
        cold.speakerId = packed.front().speakerId;
        cold.eventType = "summary";
        cold.location = packed.front().location;
        cold.gameTime = packed.front().gameTime;
        cold.importance = packed.front().importance;
        for (const LayerRecord& record : packed) {
            cold.emotionalWeight = std::max(cold.emotionalWeight, record.emotionalWeight);
            cold.importance = std::max(cold.importance, record.importance);
            cold.bornTurn = std::min(cold.bornTurn, record.bornTurn);
        }
        fillTermFreq(&cold);
        cold_.push_back(cold);
        warm_.erase(warm_.begin(),
                    warm_.begin() + static_cast<std::ptrdiff_t>(overflow));
        changed = true;
    }

    const std::size_t coldCapacity =
        forgettingPolicy_.coldCapacity > 0 ? forgettingPolicy_.coldCapacity : kColdMax;
    if (cold_.size() > coldCapacity) {
        const std::size_t overflow = cold_.size() - coldCapacity;
        std::vector<std::size_t> order(cold_.size());
        for (std::size_t i = 0; i < order.size(); ++i) {
            order[i] = i;
        }
        std::sort(order.begin(), order.end(),
                  [this](std::size_t a, std::size_t b) {
                      const double left = retentionScore(cold_[a]);
                      const double right = retentionScore(cold_[b]);
                      if (left != right) {
                          return left < right;
                      }
                      if (cold_[a].bornTurn != cold_[b].bornTurn) {
                          return cold_[a].bornTurn < cold_[b].bornTurn;
                      }
                      return cold_[a].text < cold_[b].text;
                  });
        std::set<std::size_t> dropped(order.begin(),
                                      order.begin() + static_cast<std::ptrdiff_t>(overflow));
        std::vector<LayerRecord> keptCold;
        keptCold.reserve(coldCapacity);
        for (std::size_t i = 0; i < cold_.size(); ++i) {
            if (dropped.count(i) == 0) {
                keptCold.push_back(cold_[i]);
            }
        }
        cold_.swap(keptCold);
        forgottenCount_ += overflow;
        changed = true;
    }
    return changed;
}

bool MemoryBank::rewriteLayerFiles() const {
    return rewriteLayerFile(layerFilePath("hot"), hot_) &&
           rewriteLayerFile(layerFilePath("warm"), warm_) &&
           rewriteLayerFile(layerFilePath("cold"), cold_);
}

bool MemoryBank::rewriteLayerFile(const std::string& path,
                                 const std::vector<LayerRecord>& records) const {
    std::ostringstream out;
    out << edai::schema::header(edai::schema::kMemoryLayerName,
                                edai::schema::kMemoryLayer)
        << "\n";
    for (std::size_t i = 0; i < records.size(); ++i) {
        out << "v2|" << formatWeight(records[i].emotionalWeight) << "|"
            << records[i].bornTurn << "|"
            << sanitizeField(records[i].appearanceID) << "|"
            << sanitizeField(records[i].speakerId) << "|"
            << sanitizeField(records[i].eventType) << "|"
            << sanitizeField(records[i].location) << "|"
            << sanitizeField(records[i].gameTime) << "|"
            << formatWeight(records[i].importance) << "|"
            << sanitizeField(records[i].text) << "\n";
    }
    return edai::atomicWriteFile(path, out.str());
}

bool MemoryBank::loadLayerFile(const std::string& path, std::vector<LayerRecord>* records) {
    if (records == nullptr) {
        return false;
    }
    records->clear();
    std::ifstream in(path.c_str());
    if (!in.is_open()) {
        return false;
    }
    std::string line;
    while (std::getline(in, line)) {
        const std::string cleaned = trim(line);
        if (edai::schema::isHeader(cleaned)) {
            const edai::schema::Header parsed =
                edai::schema::parseHeader(cleaned);
            if (!edai::schema::accepts(parsed, edai::schema::kMemoryLayerName,
                                       edai::schema::kMemoryLayer)) {
                records->clear();
                return false;
            }
            continue;
        }
        if (cleaned.empty()) {
            continue;
        }
        LayerRecord rec;
        rec.emotionalWeight = 0.2;
        rec.bornTurn = 0;
        rec.eventType = "dialogue";
        rec.importance = 0.2;
        if (cleaned.compare(0, 3, "v2|") == 0) {
            std::vector<std::string> parts;
            std::size_t start = 3;
            for (int i = 0; i < 8; ++i) {
                const std::size_t bar = cleaned.find('|', start);
                if (bar == std::string::npos) {
                    parts.clear();
                    break;
                }
                parts.push_back(cleaned.substr(start, bar - start));
                start = bar + 1;
            }
            if (parts.size() == 8) {
                std::istringstream wss(parts[0]);
                wss >> rec.emotionalWeight;
                std::istringstream tss(parts[1]);
                tss >> rec.bornTurn;
                rec.appearanceID = parts[2];
                rec.speakerId = parts[3];
                rec.eventType = parts[4].empty() ? std::string("dialogue") : parts[4];
                rec.location = parts[5];
                rec.gameTime = parts[6];
                std::istringstream iss(parts[7]);
                iss >> rec.importance;
                rec.text = cleaned.substr(start);
            } else {
                rec.text = cleaned;
                rec.speakerId = speakerFromText(rec.text);
            }
        } else {
            std::vector<std::string> parts;
            std::size_t start = 0;
            for (int i = 0; i < 4; ++i) {
                const std::size_t bar = cleaned.find('|', start);
                if (bar == std::string::npos) {
                    parts.clear();
                    break;
                }
                parts.push_back(cleaned.substr(start, bar - start));
                start = bar + 1;
            }
            if (parts.size() == 4) {
                std::istringstream wss(parts[0]);
                wss >> rec.emotionalWeight;
                std::istringstream tss(parts[1]);
                tss >> rec.bornTurn;
                rec.appearanceID = parts[2];
                rec.speakerId = parts[3];
                rec.text = cleaned.substr(start);
            } else {
                const std::size_t first = cleaned.find('|');
                const std::size_t second =
                    first == std::string::npos ? std::string::npos
                                               : cleaned.find('|', first + 1);
                if (first != std::string::npos && second != std::string::npos) {
                    std::istringstream wss(cleaned.substr(0, first));
                    wss >> rec.emotionalWeight;
                    std::istringstream tss(cleaned.substr(first + 1, second - first - 1));
                    tss >> rec.bornTurn;
                    rec.text = cleaned.substr(second + 1);
                } else {
                    rec.text = cleaned;
                }
                rec.speakerId = speakerFromText(rec.text);
            }
        }
        if (rec.importance <= 0.0) {
            rec.importance = rec.emotionalWeight;
        }
        rec.text = sanitizeField(rec.text);
        if (rec.speakerId.empty()) {
            rec.speakerId = speakerFromText(rec.text);
        }
        fillTermFreq(&rec);
        records->push_back(rec);
    }
    return true;
}

void MemoryBank::rebuildLayersFromRecords() {
    hot_.clear();
    warm_.clear();
    cold_.clear();
    currentTurn_ = 0;
    forgottenCount_ = 0;
    for (std::size_t i = 0; i < records_.size(); ++i) {
        addToHot(records_[i].text, 0.2, currentAppearance_, speakerFromText(records_[i].text));
        compressLayers();
    }
}

void MemoryBank::fillTermFreq(LayerRecord* record) const {
    if (record == nullptr) {
        return;
    }
    record->termFreq.clear();
    const std::vector<std::string> tokens = extractIndexTokens(record->text);
    for (std::size_t i = 0; i < tokens.size(); ++i) {
        record->termFreq[tokens[i]] += 1;
    }
    record->embedding = edai::TextSimilarity::embed(record->text);
}

std::vector<MemoryBank::Hit> MemoryBank::searchLayer(const std::vector<LayerRecord>& records,
                                                     const std::string& query, int topK,
                                                     Layer layer) const {
    std::vector<Hit> hits;
    if (topK <= 0 || query.empty() || records.empty()) {
        return hits;
    }
    const std::vector<std::string> tokens = extractIndexTokens(query);
    if (tokens.empty()) {
        return hits;
    }
    std::map<std::string, int> docFreq;
    for (std::size_t i = 0; i < tokens.size(); ++i) {
        if (docFreq.count(tokens[i]) != 0) {
            continue;
        }
        for (std::size_t j = 0; j < records.size(); ++j) {
            if (records[j].termFreq.count(tokens[i]) != 0) {
                ++docFreq[tokens[i]];
            }
        }
    }

    std::map<int, int> lexicalScores;
    int maxRawScore = 0;
    for (std::size_t i = 0; i < tokens.size(); ++i) {
        // Common tokens such as a lone "剑" should not outweigh a rare phrase
        // like "碎星剑" just because every training note contains them.
        const double idf = 1.0 + std::log((static_cast<double>(records.size()) + 1.0) /
                                          (static_cast<double>(docFreq[tokens[i]]) + 1.0));
        const int weight = std::max(
            1, static_cast<int>(std::lround(tokenWeight(tokens[i]) * idf)));
        for (std::size_t j = 0; j < records.size(); ++j) {
            std::map<std::string, int>::const_iterator freqIt =
                records[j].termFreq.find(tokens[i]);
            if (freqIt == records[j].termFreq.end()) {
                continue;
            }
            const int recordId = static_cast<int>(j);
            lexicalScores[recordId] += freqIt->second * weight;
            maxRawScore = std::max(maxRawScore, lexicalScores[recordId]);
        }
    }

    const std::vector<float> queryEmbedding = edai::TextSimilarity::embed(query);
    std::set<int> candidates;
    for (const auto& entry : lexicalScores) {
        if (entry.second > 0) {
            candidates.insert(entry.first);
        }
    }
    for (std::size_t i = 0; i < records.size(); ++i) {
        const double semantic =
            edai::TextSimilarity::cosine(queryEmbedding, records[i].embedding);
        if (semantic >= edai::TextSimilarity::kSemanticCandidateThreshold) {
            candidates.insert(static_cast<int>(i));
        }
    }

    struct RankedHit {
        int recordId;
        int rawScore;
        double semantic;
        edai::HybridTextScore hybrid;
    };
    std::vector<RankedHit> ranked;
    ranked.reserve(candidates.size());
    for (int recordId : candidates) {
        const auto scoreIt = lexicalScores.find(recordId);
        const int raw = scoreIt == lexicalScores.end() ? 0 : scoreIt->second;
        const double semantic = edai::TextSimilarity::cosine(
            queryEmbedding, records[static_cast<std::size_t>(recordId)].embedding);
        const edai::HybridTextScore hybrid =
            edai::TextSimilarity::combine(raw, maxRawScore, semantic);
        if (hybrid.hybrid <= 0.0) {
            continue;
        }
        ranked.push_back({recordId, raw, semantic, hybrid});
    }
    std::sort(ranked.begin(), ranked.end(),
              [](const RankedHit& a, const RankedHit& b) {
                  if (a.hybrid.hybrid != b.hybrid.hybrid) {
                      return a.hybrid.hybrid > b.hybrid.hybrid;
                  }
                  if (a.rawScore != b.rawScore) {
                      return a.rawScore > b.rawScore;
                  }
                  return a.recordId < b.recordId;
              });
    const int limit = std::min(topK, static_cast<int>(ranked.size()));
    hits.reserve(static_cast<std::size_t>(limit));
    for (int i = 0; i < limit; ++i) {
        Hit hit;
        const LayerRecord& rec =
            records[static_cast<std::size_t>(ranked[static_cast<std::size_t>(i)].recordId)];
        hit.text = rec.text;
        hit.role = role_;
        hit.score = ranked[static_cast<std::size_t>(i)].rawScore;
        hit.layer = layer;
        hit.layerLabel = layerLabel(layer);
        hit.emotionalWeight = rec.emotionalWeight;
        hit.appearanceID = rec.appearanceID;
        hit.speakerId = rec.speakerId;
        hit.eventType = rec.eventType;
        hit.location = rec.location;
        hit.gameTime = rec.gameTime;
        hit.importance = rec.importance;
        hit.keywordScore = ranked[static_cast<std::size_t>(i)].hybrid.keyword;
        hit.semanticScore = ranked[static_cast<std::size_t>(i)].semantic;
        hit.hybridScore = ranked[static_cast<std::size_t>(i)].hybrid.hybrid;
        hit.matchReason = ranked[static_cast<std::size_t>(i)].hybrid.reason;
        hits.push_back(hit);
    }
    return hits;
}

bool MemoryBank::isSpeakerTag(const std::string& role) {
    return role == "user" || role == "assistant";
}

void MemoryBank::indexRecord(const std::string& text) {
    const std::vector<std::string> tokens = extractIndexTokens(text);
    Record record;
    record.text = text;
    for (std::size_t i = 0; i < tokens.size(); ++i) {
        record.termFreq[tokens[i]] += 1;
    }
    const int recordId = static_cast<int>(records_.size());
    records_.push_back(record);
    for (std::map<std::string, int>::const_iterator it = record.termFreq.begin();
         it != record.termFreq.end(); ++it) {
        std::vector<int>& posting = invertedIndex_[it->first];
        if (posting.empty() || posting.back() != recordId) {
            posting.push_back(recordId);
        }
    }
}

std::vector<std::string> MemoryBank::extractIndexTokens(const std::string& text) const {
    const Tokenizer::Result result = tokenizer_.tokenize(text);
    std::vector<std::string> tokens;
    tokens.reserve(result.allTokens.size());
    for (std::size_t i = 0; i < result.allTokens.size(); ++i) {
        if (isMeaningfulToken(result.allTokens[i])) {
            tokens.push_back(result.allTokens[i]);
        }
    }
    return tokens;
}

std::string MemoryBank::layerFilePath(const char* suffix) const {
    return joinPath(directory_, "memory_bank_" + role_ + "." + suffix + ".txt");
}

std::string MemoryBank::trim(const std::string& text) {
    const std::string space = " \t\r\n";
    const std::size_t start = text.find_first_not_of(space);
    if (start == std::string::npos) {
        return std::string();
    }
    const std::size_t end = text.find_last_not_of(space);
    return text.substr(start, end - start + 1);
}

std::string MemoryBank::sanitizeField(const std::string& text) {
    std::string out = trim(text);
    for (std::size_t i = 0; i < out.size(); ++i) {
        if (out[i] == '|' || out[i] == '\n' || out[i] == '\r') {
            out[i] = ' ';
        }
    }
    return InputValidator::neutralizeChatMl(out);
}

bool MemoryBank::isMeaningfulToken(const std::string& token) {
    if (token.empty() || stopTokens().count(token) != 0) {
        return false;
    }
    bool allSymbol = true;
    for (std::size_t i = 0; i < token.size(); ++i) {
        if (!isAsciiPunctuationOrSpace(static_cast<unsigned char>(token[i]))) {
            allSymbol = false;
            break;
        }
    }
    if (allSymbol) {
        return false;
    }
    return containsAlnumOrCjk(token);
}

int MemoryBank::tokenWeight(const std::string& token) {
    return Tokenizer::splitUtf8Chars(token).size() == 2 ? 3 : 1;
}

std::string MemoryBank::joinPath(const std::string& directory, const std::string& fileName) {
    if (directory.empty() || directory == ".") {
        return fileName;
    }
    const char last = directory[directory.size() - 1];
    if (last == '/' || last == '\\') {
        return directory + fileName;
    }
    return directory + "/" + fileName;
}

std::string MemoryBank::extractQuoted(const std::string& text, std::size_t from) {
    const std::size_t colon = text.find(':', from);
    if (colon == std::string::npos) {
        return std::string();
    }
    const std::size_t firstQuote = text.find('"', colon + 1);
    if (firstQuote == std::string::npos) {
        return std::string();
    }
    const std::size_t secondQuote = text.find('"', firstQuote + 1);
    if (secondQuote == std::string::npos) {
        return std::string();
    }
    return text.substr(firstQuote + 1, secondQuote - firstQuote - 1);
}

std::string MemoryBank::truncateUtf8(const std::string& text, std::size_t maxChars) {
    const std::string clamped = clampUtf8Chars(text, maxChars);
    if (clamped.size() == text.size()) {
        return text;
    }
    return clamped + "…";
}

std::string MemoryBank::clampUtf8Chars(const std::string& text, std::size_t maxChars) {
    const std::vector<std::string> chars = Tokenizer::splitUtf8Chars(text);
    if (chars.size() <= maxChars) {
        return text;
    }
    std::string out;
    for (std::size_t i = 0; i < maxChars; ++i) {
        out += chars[i];
    }
    return out;
}

std::string MemoryBank::summarizeWarm(const std::string& text) {
    return truncateUtf8(text, 24);
}

std::string MemoryBank::summarizeCold(const std::vector<LayerRecord>& records) {
    std::string joined;
    const std::size_t limit = std::min<std::size_t>(3, records.size());
    for (std::size_t i = 0; i < limit; ++i) {
        if (i > 0) {
            joined += "；";
        }
        joined += truncateUtf8(records[i].text, 12);
    }
    if (joined.empty()) {
        return "一段模糊的旧事。";
    }
    return "曾记得：" + joined + "。";
}

std::string MemoryBank::applyWarmSummary(const std::string& text) const {
    if (enableLlmSummary_ && warmSummarizer_) {
        const std::string summarized = warmSummarizer_(text);
        if (!summarized.empty()) {
            return clampUtf8Chars(summarized,
                                  static_cast<std::size_t>(kWarmSummaryCharLimit));
        }
    }
    return summarizeWarm(text);
}

std::string MemoryBank::applyColdSummary(const std::vector<LayerRecord>& records) const {
    std::string packed;
    for (std::size_t i = 0; i < records.size(); ++i) {
        if (i > 0) {
            packed += "；";
        }
        packed += records[i].text;
    }
    if (enableLlmSummary_ && coldSummarizer_) {
        const std::string summarized = coldSummarizer_(packed);
        if (!summarized.empty()) {
            return clampUtf8Chars(summarized, static_cast<std::size_t>(kColdCharLimit));
        }
    }
    return summarizeCold(records);
}

int MemoryBank::retentionWindow(double weight) {
    int window = kHotWindow;
    if (weight >= kHighWeight) {
        window += kHighWeightBonus;
    }
    return window;
}

double MemoryBank::retentionScore(const LayerRecord& record) const {
    const int age = std::max(0, currentTurn_ - record.bornTurn);
    const double recency = 1.0 / (1.0 + static_cast<double>(age) / 20.0);
    const double score =
        record.importance * forgettingPolicy_.importanceWeight +
        record.emotionalWeight * forgettingPolicy_.emotionalWeight +
        recency * forgettingPolicy_.recencyWeight;
    return std::max(0.0, std::min(1.0, score));
}

std::string MemoryBank::speakerFromText(const std::string& text) {
    const std::size_t colon = text.find(": ");
    if (colon == std::string::npos || colon == 0 || colon > 24) {
        return std::string();
    }
    return sanitizeSpeakerId(text.substr(0, colon));
}

std::string MemoryBank::joinPrefixed(const std::vector<std::string>& lines, Layer) {
    std::string out;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (i > 0) {
            out += "；";
        }
        out += lines[i];
    }
    return out;
}

int MemoryBank::parseLeadingInt(const std::string& text, bool* ok) {
    if (ok != nullptr) {
        *ok = false;
    }
    if (text.empty()) {
        return 0;
    }
    int sign = 1;
    std::size_t i = 0;
    if (text[0] == '-') {
        sign = -1;
        ++i;
    }
    if (i >= text.size() || std::isdigit(static_cast<unsigned char>(text[i])) == 0) {
        return 0;
    }
    int value = 0;
    for (; i < text.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if (std::isdigit(c) == 0) {
            break;
        }
        value = value * 10 + (c - '0');
    }
    if (ok != nullptr) {
        *ok = true;
    }
    return value * sign;
}

bool MemoryBank::isAllowedSpeaker(const std::string& role) const {
    return isSpeakerTag(role) || role == role_ || role == currentSpeaker_ ||
           role == "player";
}
