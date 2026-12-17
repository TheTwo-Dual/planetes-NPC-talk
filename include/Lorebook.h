#ifndef EDAI_LOREBOOK_H
#define EDAI_LOREBOOK_H

#include <map>
#include <string>
#include <vector>

class Lorebook {
public:
    struct Match {
        std::string keyword;
        std::string lore;
    };

    Lorebook();

    void addEntry(const std::string& keyword, const std::string& lore);
    bool loadFromFile(const std::string& path);
    bool saveToFile(const std::string& path) const;

    std::vector<Match> match(const std::string& userInput) const;
    std::string formatMatches(const std::string& userInput) const;

    void clear();
    std::size_t size() const;
    const std::map<std::string, std::string>& entries() const;

private:
    std::map<std::string, std::string> entries_;

    static std::string trim(const std::string& text);
};

#endif
