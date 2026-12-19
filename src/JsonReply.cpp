#include "JsonReply.h"

#include <cctype>
#include <map>
#include <string>
#include <vector>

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

std::string escapeJson(const std::string& text) {
    std::string out;
    out.reserve(text.size() + 8);
    for (std::size_t i = 0; i < text.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    static const char kHex[] = "0123456789abcdef";
                    out += "\\u00";
                    out.push_back(kHex[(c >> 4) & 0x0F]);
                    out.push_back(kHex[c & 0x0F]);
                } else {
                    out.push_back(static_cast<char>(c));
                }
                break;
        }
    }
    return out;
}

void skipWs(const std::string& text, std::size_t* pos) {
    while (*pos < text.size() &&
           std::isspace(static_cast<unsigned char>(text[*pos])) != 0) {
        ++(*pos);
    }
}

void appendUtf8(unsigned int cp, std::string* out) {
    if (cp <= 0x7F) {
        out->push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FF) {
        out->push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out->push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp <= 0xFFFF) {
        out->push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out->push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out->push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out->push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out->push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out->push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out->push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

int hexDigit(char c) {
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

bool readHex4(const std::string& text, std::size_t* pos, unsigned int* value) {
    if (*pos + 4 > text.size()) {
        return false;
    }
    unsigned int parsed = 0;
    for (int i = 0; i < 4; ++i) {
        const int digit = hexDigit(text[*pos + static_cast<std::size_t>(i)]);
        if (digit < 0) {
            return false;
        }
        parsed = (parsed << 4) | static_cast<unsigned int>(digit);
    }
    *pos += 4;
    *value = parsed;
    return true;
}

bool parseString(const std::string& text, std::size_t* pos, std::string* out) {
    if (*pos >= text.size() || text[*pos] != '"') {
        return false;
    }
    ++(*pos);
    out->clear();
    while (*pos < text.size()) {
        const unsigned char c = static_cast<unsigned char>(text[*pos]);
        if (c == '"') {
            ++(*pos);
            return true;
        }
        if (c == '\\') {
            ++(*pos);
            if (*pos >= text.size()) {
                return false;
            }
            const char escaped = text[*pos];
            ++(*pos);
            switch (escaped) {
                case '"': out->push_back('"'); break;
                case '\\': out->push_back('\\'); break;
                case '/': out->push_back('/'); break;
                case 'b': out->push_back('\b'); break;
                case 'f': out->push_back('\f'); break;
                case 'n': out->push_back('\n'); break;
                case 'r': out->push_back('\r'); break;
                case 't': out->push_back('\t'); break;
                case 'u': {
                    unsigned int cp = 0;
                    if (!readHex4(text, pos, &cp)) {
                        appendUtf8(0xFFFD, out);
                        break;
                    }
                    if (cp >= 0xD800 && cp <= 0xDBFF &&
                        *pos + 1 < text.size() && text[*pos] == '\\' &&
                        text[*pos + 1] == 'u') {
                        const std::size_t saved = *pos;
                        *pos += 2;
                        unsigned int low = 0;
                        if (readHex4(text, pos, &low) && low >= 0xDC00 && low <= 0xDFFF) {
                            cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                        } else {
                            *pos = saved;
                            cp = 0xFFFD;
                        }
                    }
                    // A lone surrogate is not valid UTF-8; keep the output
                    // valid by replacing it instead of encoding a surrogate.
                    if (cp >= 0xD800 && cp <= 0xDFFF) {
                        cp = 0xFFFD;
                    }
                    appendUtf8(cp, out);
                    break;
                }
                default:
                    out->push_back(escaped);
                    break;
            }
            continue;
        }
        out->push_back(static_cast<char>(c));
        ++(*pos);
    }
    return false;
}

bool skipArray(const std::string& text, std::size_t* pos) {
    if (*pos >= text.size() || text[*pos] != '[') {
        return false;
    }
    int depth = 0;
    bool inString = false;
    bool escape = false;
    while (*pos < text.size()) {
        const char c = text[*pos];
        ++(*pos);
        if (inString) {
            if (escape) {
                escape = false;
            } else if (c == '\\') {
                escape = true;
            } else if (c == '"') {
                inString = false;
            }
            continue;
        }
        if (c == '"') {
            inString = true;
        } else if (c == '[' || c == '{') {
            ++depth;
        } else if (c == ']' || c == '}') {
            --depth;
            if (depth == 0) {
                return true;
            }
        }
    }
    return false;
}

bool skipValue(const std::string& text, std::size_t* pos);

bool parseStringMap(const std::string& text, std::size_t* pos,
                    std::map<std::string, std::string>* out, int depth) {
    if (depth > 8) {
        return false;
    }
    skipWs(text, pos);
    if (*pos >= text.size() || text[*pos] != '{') {
        return false;
    }
    ++(*pos);
    skipWs(text, pos);
    if (*pos < text.size() && text[*pos] == '}') {
        ++(*pos);
        return true;
    }
    while (*pos < text.size()) {
        skipWs(text, pos);
        std::string key;
        if (!parseString(text, pos, &key)) {
            return false;
        }
        skipWs(text, pos);
        if (*pos >= text.size() || text[*pos] != ':') {
            return false;
        }
        ++(*pos);
        skipWs(text, pos);
        if (*pos < text.size() && text[*pos] == '"') {
            std::string value;
            if (!parseString(text, pos, &value)) {
                return false;
            }
            (*out)[key] = value;
        } else if (!skipValue(text, pos)) {
            return false;
        }
        skipWs(text, pos);
        if (*pos < text.size() && text[*pos] == ',') {
            ++(*pos);
            continue;
        }
        if (*pos < text.size() && text[*pos] == '}') {
            ++(*pos);
            return true;
        }
        return false;
    }
    return false;
}

struct Member {
    bool isObject = false;
    std::string text;
    std::map<std::string, std::string> object;
};

using Members = std::map<std::string, Member>;

bool parseObjectMembers(const std::string& text, std::size_t* pos, Members* out,
                        int depth) {
    if (depth > 8) {
        return false;
    }
    skipWs(text, pos);
    if (*pos >= text.size() || text[*pos] != '{') {
        return false;
    }
    ++(*pos);
    skipWs(text, pos);
    if (*pos < text.size() && text[*pos] == '}') {
        ++(*pos);
        return true;
    }
    while (*pos < text.size()) {
        skipWs(text, pos);
        std::string key;
        if (!parseString(text, pos, &key)) {
            return false;
        }
        skipWs(text, pos);
        if (*pos >= text.size() || text[*pos] != ':') {
            return false;
        }
        ++(*pos);
        skipWs(text, pos);
        Member member;
        if (*pos < text.size() && text[*pos] == '"') {
            if (!parseString(text, pos, &member.text)) {
                return false;
            }
        } else if (*pos < text.size() && text[*pos] == '{') {
            member.isObject = true;
            if (!parseStringMap(text, pos, &member.object, depth + 1)) {
                return false;
            }
        } else if (!skipValue(text, pos)) {
            return false;
        }
        (*out)[key] = member;
        skipWs(text, pos);
        if (*pos < text.size() && text[*pos] == ',') {
            ++(*pos);
            continue;
        }
        if (*pos < text.size() && text[*pos] == '}') {
            ++(*pos);
            return true;
        }
        return false;
    }
    return false;
}

bool skipValue(const std::string& text, std::size_t* pos) {
    skipWs(text, pos);
    if (*pos >= text.size()) {
        return false;
    }
    const char c = text[*pos];
    if (c == '"') {
        std::string dummy;
        return parseString(text, pos, &dummy);
    }
    if (c == '{') {
        std::map<std::string, std::string> dummy;
        return parseStringMap(text, pos, &dummy, 0);
    }
    if (c == '[') {
        return skipArray(text, pos);
    }
    while (*pos < text.size() && text[*pos] != ',' && text[*pos] != '}' &&
           text[*pos] != ']') {
        ++(*pos);
    }
    return true;
}

std::string memberString(const Members& members,
                         const std::vector<std::string>& keys) {
    for (const std::string& key : keys) {
        const Members::const_iterator it = members.find(key);
        if (it != members.end() && !it->second.isObject) {
            return it->second.text;
        }
    }
    return std::string();
}

bool applyStateField(const std::string& key, const std::string& value,
                     GameContext* ctx) {
    if (ctx == nullptr || value.empty()) {
        return false;
    }
    if (key == "时间") {
        ctx->gameTime = value;
        return true;
    }
    if (key == "地点" || key == "位置" || key == "场景") {
        ctx->npcLocation = value;
        return true;
    }
    if (key == "状态" || key == "动作状态") {
        ctx->npcState = value;
        return true;
    }
    if (key == "玩家状态") {
        ctx->playerState = value;
        return true;
    }
    if (key == "天气") {
        ctx->weather = value;
        return true;
    }
    if (key == "事件") {
        ctx->lastEvent = value;
        return true;
    }
    return ctx->setField(key, value);
}

}  // namespace

JsonReply JsonReply::parse(const std::string& text) {
    JsonReply reply;
    reply.raw = text;

    const std::size_t start = text.find('{');
    if (start == std::string::npos) {
        reply.error = "未找到 JSON 对象";
        return reply;
    }

    std::size_t pos = start;
    Members members;
    if (!parseObjectMembers(text, &pos, &members, 0)) {
        reply.error = "JSON 对象解析失败";
        return reply;
    }

    reply.action = trim(memberString(members, {"action", "emote", "expression"}));
    reply.dialogue =
        trim(memberString(members, {"dialogue", "text", "speech", "reply"}));
    reply.emotion = trim(memberString(members, {"emotion", "mood"}));

    if (reply.dialogue.empty()) {
        reply.error = "JSON 缺少 dialogue 字段";
        return reply;
    }

    const Members::const_iterator stateIt = members.find("state");
    if (stateIt != members.end()) {
        if (stateIt->second.isObject) {
            for (std::map<std::string, std::string>::const_iterator it =
                     stateIt->second.object.begin();
                 it != stateIt->second.object.end(); ++it) {
                if (applyStateField(it->first, it->second, &reply.state)) {
                    reply.hasState = true;
                }
            }
        } else if (!stateIt->second.text.empty()) {
            reply.state.npcState = stateIt->second.text;
            reply.hasState = true;
        }
    }

    // Also accept state fields at the top level, e.g.
    // {"action":"...","dialogue":"...","weather":"下雨"}.
    if (!reply.hasState) {
        static const char* kStateKeys[] = {"time", "gameTime", "location",
                                           "npcLocation", "npcState", "playerState",
                                           "weather", "lastEvent", "event",
                                           "时间", "地点", "位置", "场景", "状态",
                                           "动作状态", "玩家状态", "天气", "事件"};
        for (const char* key : kStateKeys) {
            const Members::const_iterator it = members.find(key);
            if (it != members.end() && !it->second.isObject &&
                !it->second.text.empty() &&
                applyStateField(key, it->second.text, &reply.state)) {
                reply.hasState = true;
            }
        }
    }

    reply.ok = true;
    reply.error.clear();
    return reply;
}

std::string JsonReply::toJson() const {
    std::string out = "{\"action\":\"" + escapeJson(action) + "\",\"dialogue\":\"" +
                      escapeJson(dialogue) + "\"";
    if (!emotion.empty()) {
        out += ",\"emotion\":\"" + escapeJson(emotion) + "\"";
    }
    if (hasState) {
        std::string stateOut;
        auto appendField = [&](const char* key, const std::string& value) {
            if (value.empty()) {
                return;
            }
            if (!stateOut.empty()) {
                stateOut += ",";
            }
            stateOut += "\"";
            stateOut += key;
            stateOut += "\":\"";
            stateOut += escapeJson(value);
            stateOut += "\"";
        };
        appendField("gameTime", state.gameTime);
        appendField("npcLocation", state.npcLocation);
        appendField("npcState", state.npcState);
        appendField("playerState", state.playerState);
        appendField("weather", state.weather);
        appendField("lastEvent", state.lastEvent);
        if (!stateOut.empty()) {
            out += ",\"state\":{" + stateOut + "}";
        }
    }
    out += "}";
    return out;
}

std::string JsonReply::render(bool emoteStyle) const {
    if (action.empty()) {
        return dialogue;
    }
    if (dialogue.empty()) {
        return emoteStyle ? ("[动作] " + action) : ("（" + action + "）");
    }
    if (emoteStyle) {
        return "[动作] " + action + " / [对话] " + dialogue;
    }
    return "（" + action + "）" + dialogue;
}

std::string JsonReply::memoryText() const {
    return dialogue;
}
