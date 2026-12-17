#include "StateParser.h"

#include <cctype>

namespace {

bool isSpace(char c) {
    return std::isspace(static_cast<unsigned char>(c)) != 0;
}

}

std::string StateParser::trim(const std::string& text) {
    const std::string space = " \t\r\n";
    const std::size_t start = text.find_first_not_of(space);
    if (start == std::string::npos) {
        return std::string();
    }
    const std::size_t end = text.find_last_not_of(space);
    return text.substr(start, end - start + 1);
}

std::size_t StateParser::findMatchingBrace(const std::string& text, std::size_t open) {
    if (open >= text.size() || text[open] != '{') {
        return std::string::npos;
    }
    int depth = 0;
    bool inStr = false;
    bool escape = false;
    for (std::size_t i = open; i < text.size(); ++i) {
        const char c = text[i];
        if (inStr) {
            if (escape) {
                escape = false;
                continue;
            }
            if (c == '\\') {
                escape = true;
                continue;
            }
            if (c == '"') {
                inStr = false;
            }
            continue;
        }
        if (c == '"') {
            inStr = true;
            continue;
        }
        if (c == '{') {
            ++depth;
        } else if (c == '}') {
            --depth;
            if (depth == 0) {
                return i;
            }
        }
    }
    return std::string::npos;
}

std::string StateParser::readJsonString(const std::string& text, std::size_t* pos) {
    if (pos == nullptr || *pos >= text.size() || text[*pos] != '"') {
        return std::string();
    }
    ++(*pos);
    std::string out;
    while (*pos < text.size()) {
        const char c = text[(*pos)++];
        if (c == '\\' && *pos < text.size()) {
            const char escaped = text[(*pos)++];
            switch (escaped) {
                case 'n':
                    out.push_back('\n');
                    break;
                case 't':
                    out.push_back('\t');
                    break;
                case 'r':
                    out.push_back('\r');
                    break;
                case '"':
                    out.push_back('"');
                    break;
                case '\\':
                    out.push_back('\\');
                    break;
                default:
                    out.push_back(escaped);
            }
            continue;
        }
        if (c == '"') {
            break;
        }
        out.push_back(c);
    }
    return out;
}

bool StateParser::applyField(const std::string& key, const std::string& value,
                             GameContext* ctx) {
    if (ctx == nullptr || value.empty()) {
        return false;
    }
    if (key == "时间" || key == "gameTime" || key == "time") {
        ctx->gameTime = value;
        return true;
    }
    if (key == "位置" || key == "地点" || key == "npcLocation" || key == "location") {
        ctx->npcLocation = value;
        return true;
    }
    if (key == "状态" || key == "npcState" || key == "state") {
        ctx->npcState = value;
        return true;
    }
    if (key == "玩家状态" || key == "playerState" || key == "player") {
        ctx->playerState = value;
        return true;
    }
    if (key == "天气" || key == "weather") {
        ctx->weather = value;
        return true;
    }
    if (key == "事件" || key == "lastEvent" || key == "event") {
        ctx->lastEvent = value;
        return true;
    }
    return ctx->setField(key, value);
}

bool StateParser::parseObject(const std::string& json, GameContext* ctx) {
    if (ctx == nullptr) {
        return false;
    }
    std::size_t i = json.find('{');
    if (i == std::string::npos) {
        return false;
    }
    ++i;
    bool any = false;
    while (i < json.size()) {
        while (i < json.size() && isSpace(json[i])) {
            ++i;
        }
        if (i >= json.size() || json[i] == '}') {
            break;
        }
        if (json[i] != '"') {
            ++i;
            continue;
        }
        const std::string key = readJsonString(json, &i);
        while (i < json.size() && isSpace(json[i])) {
            ++i;
        }
        if (i >= json.size() || json[i] != ':') {
            continue;
        }
        ++i;
        while (i < json.size() && isSpace(json[i])) {
            ++i;
        }
        if (i < json.size() && json[i] == '"') {
            const std::string value = readJsonString(json, &i);
            if (applyField(key, value, ctx)) {
                any = true;
            }
        } else {
            while (i < json.size() && json[i] != ',' && json[i] != '}') {
                if (json[i] == '"') {
                    readJsonString(json, &i);
                    continue;
                }
                ++i;
            }
        }
        while (i < json.size() && json[i] != ',' && json[i] != '}') {
            ++i;
        }
        if (i < json.size() && json[i] == ',') {
            ++i;
        }
    }
    return any;
}

bool StateParser::extractJsonBlock(const std::string& text, std::size_t* start,
                                   std::size_t* end, std::string* json) {
    if (start == nullptr || end == nullptr || json == nullptr) {
        return false;
    }
    const std::string fenceJson = "```json";
    std::size_t fence = text.find(fenceJson);
    if (fence != std::string::npos) {
        std::size_t content = fence + fenceJson.size();
        while (content < text.size() && (text[content] == '\r' || text[content] == '\n')) {
            ++content;
        }
        const std::size_t close = text.find("```", content);
        if (close != std::string::npos) {
            const std::size_t openBrace = text.find('{', content);
            if (openBrace != std::string::npos && openBrace < close) {
                const std::size_t closeBrace = findMatchingBrace(text, openBrace);
                if (closeBrace != std::string::npos && closeBrace < close) {
                    *start = fence;
                    *end = close + 3;
                    *json = text.substr(openBrace, closeBrace - openBrace + 1);
                    return true;
                }
            }
        }
    }

    fence = text.find("```");
    if (fence != std::string::npos) {
        std::size_t content = fence + 3;
        while (content < text.size() && (text[content] == '\r' || text[content] == '\n')) {
            ++content;
        }
        const std::size_t close = text.find("```", content);
        if (close != std::string::npos) {
            const std::size_t openBrace = text.find('{', content);
            if (openBrace != std::string::npos && openBrace < close) {
                const std::size_t closeBrace = findMatchingBrace(text, openBrace);
                if (closeBrace != std::string::npos && closeBrace < close) {
                    *start = fence;
                    *end = close + 3;
                    *json = text.substr(openBrace, closeBrace - openBrace + 1);
                    return true;
                }
            }
        }
    }

    std::size_t search = 0;
    while (search < text.size()) {
        const std::size_t openBrace = text.find('{', search);
        if (openBrace == std::string::npos) {
            break;
        }
        const std::size_t closeBrace = findMatchingBrace(text, openBrace);
        if (closeBrace == std::string::npos) {
            break;
        }
        *start = openBrace;
        *end = closeBrace + 1;
        *json = text.substr(openBrace, closeBrace - openBrace + 1);
        return true;
    }
    return false;
}

std::string StateParser::stripThinking(const std::string& text) {
    std::string out = text;
    const std::string open = "<thinking>";
    const std::string close = "</thinking>";
    while (true) {
        const std::size_t start = out.find(open);
        if (start == std::string::npos) {
            break;
        }
        const std::size_t end = out.find(close, start);
        if (end == std::string::npos) {
            out.erase(start);
            break;
        }
        out.erase(start, end + close.size() - start);
    }
    return out;
}

void StateParser::mergeInto(const GameContext& parsed, GameContext* dest) {
    if (dest == nullptr) {
        return;
    }
    if (!parsed.gameTime.empty()) {
        dest->gameTime = parsed.gameTime;
    }
    if (!parsed.npcLocation.empty()) {
        dest->npcLocation = parsed.npcLocation;
    }
    if (!parsed.npcState.empty()) {
        dest->npcState = parsed.npcState;
    }
    if (!parsed.playerState.empty()) {
        dest->playerState = parsed.playerState;
    }
    if (!parsed.weather.empty()) {
        dest->weather = parsed.weather;
    }
    if (!parsed.lastEvent.empty()) {
        dest->lastEvent = parsed.lastEvent;
    }
}

StateParser::Result StateParser::parse(const std::string& text) {
    Result result;
    result.found = false;

    const std::string withoutThinking = stripThinking(text);
    std::size_t jsonStart = 0;
    std::size_t jsonEnd = 0;
    std::string json;
    std::string visible = withoutThinking;
    if (extractJsonBlock(withoutThinking, &jsonStart, &jsonEnd, &json)) {
        result.json = json;
        visible = withoutThinking.substr(0, jsonStart) + withoutThinking.substr(jsonEnd);
        result.found = parseObject(json, &result.context);
    }
    result.strippedText = trim(visible);
    return result;
}
