#include "UserProfile.h"

#include <fstream>
#include <sstream>
#include <stdexcept>

UserProfile::UserProfile(const std::string& filePath)
    : filePath_(filePath),
      interactionCount_(0) {
    if (filePath_.empty()) {
        throw std::invalid_argument("UserProfile file path must not be empty");
    }
}

bool UserProfile::load() {
    std::ifstream in(filePath_.c_str());
    if (!in.is_open()) {
        return false;
    }

    std::string name;
    int count = 0;
    bool sawCount = false;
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
        const std::string key = trim(cleaned.substr(0, eq));
        const std::string value = trim(cleaned.substr(eq + 1));
        if (key == "name") {
            name = value;
        } else if (key == "interactions") {
            std::istringstream iss(value);
            int parsed = 0;
            if (iss >> parsed && parsed >= 0) {
                count = parsed;
                sawCount = true;
            }
        }
    }

    displayName_ = name;
    if (sawCount) {
        interactionCount_ = count;
    }
    return true;
}

bool UserProfile::save() const {
    std::ofstream out(filePath_.c_str(), std::ios::trunc);
    if (!out.is_open()) {
        return false;
    }
    out << "name=" << displayName_ << "\n";
    out << "interactions=" << interactionCount_ << "\n";
    return static_cast<bool>(out);
}

void UserProfile::setDisplayName(const std::string& name) {
    displayName_ = trim(name);
}

void UserProfile::recordInteraction() {
    if (interactionCount_ < 2147483647) {
        ++interactionCount_;
    }
}

const std::string& UserProfile::displayName() const {
    return displayName_;
}

int UserProfile::interactionCount() const {
    return interactionCount_;
}

const std::string& UserProfile::filePath() const {
    return filePath_;
}

std::string UserProfile::resolvedName() const {
    if (displayName_.empty()) {
        return "旅人";
    }
    return displayName_;
}

std::string UserProfile::systemPromptSnippet() const {
    std::ostringstream oss;
    oss << "你正在和当前对话对象" << resolvedName() << "交流，这是第"
        << interactionCount_ << "次。";
    return oss.str();
}

std::string UserProfile::trim(const std::string& text) {
    const std::string space = " \t\r\n";
    const std::size_t start = text.find_first_not_of(space);
    if (start == std::string::npos) {
        return std::string();
    }
    const std::size_t end = text.find_last_not_of(space);
    return text.substr(start, end - start + 1);
}
