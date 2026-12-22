#ifndef EDAI_SCHEMA_VERSIONS_H
#define EDAI_SCHEMA_VERSIONS_H

#include <string>

namespace edai {
namespace schema {

// Contract anchors for files written by the backend. Loaders accept legacy
// files without a header, but every new write starts with the matching header.
inline constexpr int kPersona = 1;
inline constexpr int kPersonaState = 1;
inline constexpr int kMemoryBank = 2;
inline constexpr int kMemoryLayer = 2;
inline constexpr int kMemoryFacts = 1;
inline constexpr int kRelationshipBook = 1;
inline constexpr int kSchedule = 1;
inline constexpr int kContextTrace = 1;

inline constexpr const char* kPersonaName = "planetes.persona";
inline constexpr const char* kPersonaStateName = "planetes.persona_state";
inline constexpr const char* kMemoryBankName = "planetes.memory_bank";
inline constexpr const char* kMemoryLayerName = "planetes.memory_layer";
inline constexpr const char* kMemoryFactsName = "planetes.memory_facts";
inline constexpr const char* kRelationshipBookName = "planetes.relationship";
inline constexpr const char* kScheduleName = "planetes.schedule";

struct Header {
    bool present = false;
    bool valid = false;
    std::string name;
    int version = 0;
};

inline std::string header(const char* name, int version) {
    return std::string("#schema=") + name + ".v" + std::to_string(version);
}

inline bool isHeader(const std::string& line) {
    return line.compare(0, 8, "#schema=") == 0;
}

inline Header parseHeader(const std::string& line) {
    Header parsed;
    if (!isHeader(line)) {
        return parsed;
    }
    parsed.present = true;
    const std::string rest = line.substr(8);
    const std::size_t marker = rest.rfind(".v");
    if (marker == std::string::npos || marker == 0) {
        return parsed;
    }
    parsed.name = rest.substr(0, marker);
    const std::string versionText = rest.substr(marker + 2);
    if (versionText.empty()) {
        return parsed;
    }
    int version = 0;
    for (std::size_t i = 0; i < versionText.size(); ++i) {
        if (versionText[i] < '0' || versionText[i] > '9' ||
            version > 100000) {
            return parsed;
        }
        version = version * 10 + (versionText[i] - '0');
    }
    parsed.version = version;
    parsed.valid = !parsed.name.empty() && parsed.version > 0;
    return parsed;
}

inline bool accepts(const Header& parsed, const char* expectedName,
                    int currentVersion) {
    return parsed.valid && parsed.name == expectedName &&
           parsed.version <= currentVersion;
}

}  // namespace schema
}  // namespace edai

#endif
