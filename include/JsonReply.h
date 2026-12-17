#ifndef EDAI_JSON_REPLY_H
#define EDAI_JSON_REPLY_H

#include "GameContext.h"

#include <string>

// Parsed form of the role-play reply. The model is asked to emit only one JSON
// object; this struct is the C++ side of that contract.
struct JsonReply {
    bool ok = false;
    std::string error;
    std::string action;
    std::string dialogue;
    std::string emotion;
    GameContext state;
    bool hasState = false;
    std::string raw;

    static JsonReply parse(const std::string& text);

    // Human-facing text. emoteStyle=true renders "[动作] ... / [对话] ...";
    // otherwise it falls back to the traditional "（动作）对话" form.
    std::string render(bool emoteStyle) const;

    // What should be written to memory: dialogue only, never JSON or action.
    std::string memoryText() const;
};

#endif
