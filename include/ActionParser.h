#ifndef EDAI_ACTION_PARSER_H
#define EDAI_ACTION_PARSER_H

#include <string>

class ActionParser {
public:
    struct ToolCall {
        bool found;
        std::string action;
        std::string item;
        std::size_t jsonBegin;
        std::size_t jsonEnd;
    };

    static ToolCall parseAddItem(const std::string& text);
    // {"action": "start_quest", "quest": "任务名"}，任务名写入 item 字段。
    static ToolCall parseStartQuest(const std::string& text);
    static std::string stripJson(const std::string& text, const ToolCall& call);

private:
    static ToolCall parseActionField(const std::string& text,
                                     const std::string& action,
                                     const std::string& field);
    static std::string extractQuoted(const std::string& text, std::size_t from);
    static std::string trim(const std::string& text);
    static std::size_t findJsonObject(const std::string& text, std::size_t from,
                                      std::size_t* endOut);
};

#endif
