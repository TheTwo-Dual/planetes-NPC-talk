#ifndef EDAI_USER_PROFILE_H
#define EDAI_USER_PROFILE_H

#include <string>

class UserProfile {
public:
    explicit UserProfile(const std::string& filePath = "data/user_profile.txt");

    bool load();
    bool save() const;

    void setDisplayName(const std::string& name);
    void recordInteraction();

    const std::string& displayName() const;
    int interactionCount() const;
    const std::string& filePath() const;
    std::string resolvedName() const;
    std::string systemPromptSnippet() const;

private:
    std::string filePath_;
    std::string displayName_;
    int interactionCount_;

    static std::string trim(const std::string& text);
};

#endif
