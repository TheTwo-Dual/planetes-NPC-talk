#ifndef EDAI_GAME_CONTEXT_H
#define EDAI_GAME_CONTEXT_H

#include <string>

// Snapshot of the world state handed over by the game engine.
// The AI backend never owns a clock or a tick loop: everything here is
// injected from outside (Godot / Unity / custom C++ host).
struct GameContext {
    std::string gameTime;     // 例如 "深夜"、"清晨"
    std::string npcLocation;  // 例如 "铁匠铺"
    std::string npcState;     // 例如 "正在打铁"、"休息中"
    std::string playerState;  // 例如 "疲惫"、"满血"
    std::string weather;      // 例如 "下雨"、"晴天"
    std::string lastEvent;    // 例如 "有人来访"

    bool empty() const;
    void clear();

    // Field keys accept aliases, e.g. "time", "location", "state", "player".
    // Returns false when the key is unknown.
    bool setField(const std::string& key, const std::string& value);
    bool getField(const std::string& key, std::string* value) const;

    // Builds the natural-language scene line injected into the System Prompt.
    // Example: "现在是深夜，老周在铁匠铺，正在打铁，外面下雨，玩家现在疲惫。"
    std::string describe(const std::string& npcName = std::string()) const;

    // Minimal JSON encoding/decoding with plain string scanning (no libraries).
    std::string toJson() const;
    // Returns true when at least one known field was parsed.
    bool fromJson(const std::string& json);

    static const char* keyGameTime();
    static const char* keyNpcLocation();
    static const char* keyNpcState();
    static const char* keyPlayerState();
    static const char* keyWeather();
    static const char* keyLastEvent();
};

#endif
