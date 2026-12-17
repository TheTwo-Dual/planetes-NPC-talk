#include "ActionParser.h"

ActionParser::ToolCall ActionParser::parseAddItem(const std::string& text) {
    return parseActionField(text, "add_item", "item");
}

ActionParser::ToolCall ActionParser::parseStartQuest(const std::string& text) {
    return parseActionField(text, "start_quest", "quest");
}

ActionParser::ToolCall ActionParser::parseActionField(const std::string& text,
                                                      const std::string& action,
                                                      const std::string& field) {
    ToolCall call;
    call.found = false;
    call.jsonBegin = std::string::npos;
    call.jsonEnd = std::string::npos;
    if (text.empty() || action.empty() || field.empty()) {
        return call;
    }

    std::size_t searchFrom = 0;
    while (searchFrom < text.size()) {
        const std::size_t actionPos = text.find("\"action\"", searchFrom);
        if (actionPos == std::string::npos) {
            return call;
        }
        const std::string foundAction = extractQuoted(text, actionPos);
        if (foundAction != action) {
            searchFrom = actionPos + 8;
            continue;
        }
        const std::string fieldKey = "\"" + field + "\"";
        const std::size_t fieldPos = text.find(fieldKey, actionPos);
        if (fieldPos == std::string::npos) {
            return call;
        }
        const std::string value = extractQuoted(text, fieldPos);
        if (value.empty()) {
            return call;
        }

        std::size_t jsonEnd = 0;
        const std::size_t jsonBegin = findJsonObject(text, actionPos, &jsonEnd);
        call.found = true;
        call.action = foundAction;
        call.item = value;
        call.jsonBegin = jsonBegin;
        call.jsonEnd = jsonEnd;
        return call;
    }
    return call;
}

std::string ActionParser::stripJson(const std::string& text, const ToolCall& call) {
    if (!call.found || call.jsonBegin == std::string::npos ||
        call.jsonEnd == std::string::npos || call.jsonEnd <= call.jsonBegin ||
        call.jsonEnd > text.size()) {
        return text;
    }
    std::string out = text.substr(0, call.jsonBegin) + text.substr(call.jsonEnd);
    return trim(out);
}

std::string ActionParser::extractQuoted(const std::string& text, std::size_t from) {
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

std::string ActionParser::trim(const std::string& text) {
    const std::string space = " \t\r\n";
    const std::size_t start = text.find_first_not_of(space);
    if (start == std::string::npos) {
        return std::string();
    }
    const std::size_t end = text.find_last_not_of(space);
    return text.substr(start, end - start + 1);
}

std::size_t ActionParser::findJsonObject(const std::string& text, std::size_t from,
                                         std::size_t* endOut) {
    std::size_t begin = text.rfind('{', from);
    if (begin == std::string::npos) {
        begin = text.find('{', from);
    }
    if (begin == std::string::npos) {
        if (endOut != nullptr) {
            *endOut = std::string::npos;
        }
        return std::string::npos;
    }
    int depth = 0;
    for (std::size_t i = begin; i < text.size(); ++i) {
        if (text[i] == '{') {
            ++depth;
        } else if (text[i] == '}') {
            --depth;
            if (depth == 0) {
                if (endOut != nullptr) {
                    *endOut = i + 1;
                }
                return begin;
            }
        }
    }
    if (endOut != nullptr) {
        *endOut = std::string::npos;
    }
    return std::string::npos;
}
