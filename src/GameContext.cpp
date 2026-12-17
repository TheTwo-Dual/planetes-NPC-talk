#include "GameContext.h"

#include <cctype>
#include <vector>

namespace {

std::string normalizeKey(const std::string& key) {
    std::string out;
    for (std::size_t i = 0; i < key.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(key[i]);
        if (c == '_' || c == '-' || c == ' ' || c == '\t') {
            continue;
        }
        out.push_back(static_cast<char>(std::tolower(c)));
    }
    return out;
}

std::string escapeJson(const std::string& text) {
    std::string out;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        switch (c) {
            case '"':
                out += "\\\"";
                break;
            case '\\':
                out += "\\\\";
                break;
            case '\n':
                out += "\\n";
                break;
            case '\t':
                out += "\\t";
                break;
            case '\r':
                out += "\\r";
                break;
            default:
                out.push_back(c);
        }
    }
    return out;
}

// Extracts the string value of "key" from a flat JSON object. The parser is
// intentionally small: it understands quoted string members only and leaves
// unknown keys untouched.
void extractString(const std::string& json, const std::string& key,
                   bool* found, std::string* value) {
    if (found == nullptr || value == nullptr) {
        return;
    }
    *found = false;
    const std::string needle = "\"" + key + "\"";
    std::size_t pos = json.find(needle);
    if (pos == std::string::npos) {
        return;
    }
    pos += needle.size();
    while (pos < json.size() &&
           std::isspace(static_cast<unsigned char>(json[pos])) != 0) {
        ++pos;
    }
    if (pos >= json.size() || json[pos] != ':') {
        return;
    }
    ++pos;
    while (pos < json.size() &&
           std::isspace(static_cast<unsigned char>(json[pos])) != 0) {
        ++pos;
    }
    if (pos >= json.size() || json[pos] != '"') {
        return;
    }
    ++pos;
    std::string parsed;
    while (pos < json.size()) {
        const char c = json[pos++];
        if (c == '\\' && pos < json.size()) {
            const char escaped = json[pos++];
            switch (escaped) {
                case 'n':
                    parsed.push_back('\n');
                    break;
                case 't':
                    parsed.push_back('\t');
                    break;
                case 'r':
                    parsed.push_back('\r');
                    break;
                case '"':
                    parsed.push_back('"');
                    break;
                case '\\':
                    parsed.push_back('\\');
                    break;
                default:
                    parsed.push_back(escaped);
            }
            continue;
        }
        if (c == '"') {
            break;
        }
        parsed.push_back(c);
    }
    *found = true;
    *value = parsed;
}

void appendClause(std::vector<std::string>* parts, const std::string& clause) {
    if (parts == nullptr || clause.empty()) {
        return;
    }
    parts->push_back(clause);
}

}

const char* GameContext::keyGameTime() {
    return "gameTime";
}

const char* GameContext::keyNpcLocation() {
    return "npcLocation";
}

const char* GameContext::keyNpcState() {
    return "npcState";
}

const char* GameContext::keyPlayerState() {
    return "playerState";
}

const char* GameContext::keyWeather() {
    return "weather";
}

const char* GameContext::keyLastEvent() {
    return "lastEvent";
}

bool GameContext::empty() const {
    return gameTime.empty() && npcLocation.empty() && npcState.empty() &&
           playerState.empty() && weather.empty() && lastEvent.empty();
}

void GameContext::clear() {
    gameTime.clear();
    npcLocation.clear();
    npcState.clear();
    playerState.clear();
    weather.clear();
    lastEvent.clear();
}

bool GameContext::setField(const std::string& key, const std::string& value) {
    const std::string normalized = normalizeKey(key);
    if (normalized.empty()) {
        return false;
    }
    if (normalized == "gametime" || normalized == "time" ||
        normalized == "clock" || normalized == "worldtime") {
        gameTime = value;
        return true;
    }
    if (normalized == "npclocation" || normalized == "location" ||
        normalized == "loc" || normalized == "place" ||
        normalized == "scene") {
        npcLocation = value;
        return true;
    }
    if (normalized == "npcstate" || normalized == "state" ||
        normalized == "status" || normalized == "activity") {
        npcState = value;
        return true;
    }
    if (normalized == "playerstate" || normalized == "player" ||
        normalized == "playerstatus") {
        playerState = value;
        return true;
    }
    if (normalized == "weather" || normalized == "sky") {
        weather = value;
        return true;
    }
    if (normalized == "lastevent" || normalized == "event") {
        lastEvent = value;
        return true;
    }
    return false;
}

bool GameContext::getField(const std::string& key, std::string* value) const {
    if (value == nullptr) {
        return false;
    }
    const std::string normalized = normalizeKey(key);
    if (normalized.empty()) {
        return false;
    }
    if (normalized == "gametime" || normalized == "time" ||
        normalized == "clock" || normalized == "worldtime") {
        *value = gameTime;
        return true;
    }
    if (normalized == "npclocation" || normalized == "location" ||
        normalized == "loc" || normalized == "place" ||
        normalized == "scene") {
        *value = npcLocation;
        return true;
    }
    if (normalized == "npcstate" || normalized == "state" ||
        normalized == "status" || normalized == "activity") {
        *value = npcState;
        return true;
    }
    if (normalized == "playerstate" || normalized == "player" ||
        normalized == "playerstatus") {
        *value = playerState;
        return true;
    }
    if (normalized == "weather" || normalized == "sky") {
        *value = weather;
        return true;
    }
    if (normalized == "lastevent" || normalized == "event") {
        *value = lastEvent;
        return true;
    }
    return false;
}

std::string GameContext::describe(const std::string& npcName) const {
    std::vector<std::string> parts;

    if (!gameTime.empty()) {
        appendClause(&parts, "现在是" + gameTime);
    }

    if (!npcLocation.empty() || !npcState.empty()) {
        const std::string who = npcName.empty() ? std::string("NPC") : npcName;
        std::string clause = who;
        if (!npcLocation.empty()) {
            clause += "在" + npcLocation;
        }
        if (!npcState.empty()) {
            if (!npcLocation.empty()) {
                clause += "，";
            }
            clause += npcState;
        }
        appendClause(&parts, clause);
    }

    if (!weather.empty()) {
        appendClause(&parts, "外面" + weather);
    }

    if (!playerState.empty()) {
        appendClause(&parts, "玩家现在" + playerState);
    }

    if (!lastEvent.empty()) {
        appendClause(&parts, "最近发生" + lastEvent);
    }

    if (parts.empty()) {
        return std::string();
    }
    std::string out;
    for (std::size_t i = 0; i < parts.size(); ++i) {
        if (i > 0) {
            out += "，";
        }
        out += parts[i];
    }
    out += "。";
    return out;
}

std::string GameContext::toJson() const {
    std::string out = "{";
    out += "\"" + std::string(keyGameTime()) + "\":\"" + escapeJson(gameTime) + "\",";
    out += "\"" + std::string(keyNpcLocation()) + "\":\"" + escapeJson(npcLocation) + "\",";
    out += "\"" + std::string(keyNpcState()) + "\":\"" + escapeJson(npcState) + "\",";
    out += "\"" + std::string(keyPlayerState()) + "\":\"" + escapeJson(playerState) + "\",";
    out += "\"" + std::string(keyWeather()) + "\":\"" + escapeJson(weather) + "\",";
    out += "\"" + std::string(keyLastEvent()) + "\":\"" + escapeJson(lastEvent) + "\"";
    out += "}";
    return out;
}

bool GameContext::fromJson(const std::string& json) {
    bool any = false;
    bool found = false;
    std::string value;

    extractString(json, keyGameTime(), &found, &value);
    if (found) {
        gameTime = value;
        any = true;
    }
    extractString(json, keyNpcLocation(), &found, &value);
    if (found) {
        npcLocation = value;
        any = true;
    }
    extractString(json, keyNpcState(), &found, &value);
    if (found) {
        npcState = value;
        any = true;
    }
    extractString(json, keyPlayerState(), &found, &value);
    if (found) {
        playerState = value;
        any = true;
    }
    extractString(json, keyWeather(), &found, &value);
    if (found) {
        weather = value;
        any = true;
    }
    extractString(json, keyLastEvent(), &found, &value);
    if (found) {
        lastEvent = value;
        any = true;
    }
    return any;
}
