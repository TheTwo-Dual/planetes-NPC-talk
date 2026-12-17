#ifndef EDAI_STATE_PARSER_H
#define EDAI_STATE_PARSER_H

#include "GameContext.h"

#include <string>

class StateParser {
public:
    struct Result {
        bool found;
        GameContext context;
        std::string json;
        std::string strippedText;
    };

    static Result parse(const std::string& text);
    static std::string stripThinking(const std::string& text);
    static void mergeInto(const GameContext& parsed, GameContext* dest);

private:
    static std::string trim(const std::string& text);
    static std::size_t findMatchingBrace(const std::string& text, std::size_t open);
    static bool extractJsonBlock(const std::string& text, std::size_t* start,
                                 std::size_t* end, std::string* json);
    static bool parseObject(const std::string& json, GameContext* ctx);
    static bool applyField(const std::string& key, const std::string& value,
                           GameContext* ctx);
    static std::string readJsonString(const std::string& text, std::size_t* pos);
};

#endif
