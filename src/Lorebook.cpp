#include "Lorebook.h"

#include <fstream>
#include <sstream>
#include <stdexcept>

Lorebook::Lorebook() = default;

void Lorebook::addEntry(const std::string& keyword, const std::string& lore) {
    const std::string key = trim(keyword);
    const std::string value = trim(lore);
    if (key.empty() || value.empty()) {
        return;
    }
    entries_[key] = value;
}

bool Lorebook::loadFromFile(const std::string& path) {
    if (path.empty()) {
        throw std::invalid_argument("Lorebook path must not be empty");
    }
    std::ifstream in(path.c_str());
    if (!in.is_open()) {
        return false;
    }
    entries_.clear();
    std::string line;
    while (std::getline(in, line)) {
        const std::string cleaned = trim(line);
        if (cleaned.empty() || cleaned[0] == '#') {
            continue;
        }
        const std::size_t eq = cleaned.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        addEntry(cleaned.substr(0, eq), cleaned.substr(eq + 1));
    }
    return true;
}

bool Lorebook::saveToFile(const std::string& path) const {
    if (path.empty()) {
        return false;
    }
    std::ofstream out(path.c_str(), std::ios::trunc);
    if (!out.is_open()) {
        return false;
    }
    for (std::map<std::string, std::string>::const_iterator it = entries_.begin();
         it != entries_.end(); ++it) {
        out << it->first << "=" << it->second << "\n";
    }
    return static_cast<bool>(out);
}

std::vector<Lorebook::Match> Lorebook::match(const std::string& userInput) const {
    std::vector<Match> hits;
    if (userInput.empty() || entries_.empty()) {
        return hits;
    }
    for (std::map<std::string, std::string>::const_iterator it = entries_.begin();
         it != entries_.end(); ++it) {
        if (userInput.find(it->first) != std::string::npos) {
            Match found;
            found.keyword = it->first;
            found.lore = it->second;
            hits.push_back(found);
        }
    }
    return hits;
}

std::string Lorebook::formatMatches(const std::string& userInput) const {
    const std::vector<Match> hits = match(userInput);
    if (hits.empty()) {
        return std::string();
    }
    std::ostringstream oss;
    oss << "【世界设定】";
    for (std::size_t i = 0; i < hits.size(); ++i) {
        if (i > 0) {
            oss << "；";
        }
        oss << hits[i].lore;
    }
    return oss.str();
}

void Lorebook::clear() {
    entries_.clear();
}

std::size_t Lorebook::size() const {
    return entries_.size();
}

const std::map<std::string, std::string>& Lorebook::entries() const {
    return entries_;
}

std::string Lorebook::trim(const std::string& text) {
    const std::string space = " \t\r\n";
    const std::size_t start = text.find_first_not_of(space);
    if (start == std::string::npos) {
        return std::string();
    }
    const std::size_t end = text.find_last_not_of(space);
    return text.substr(start, end - start + 1);
}
