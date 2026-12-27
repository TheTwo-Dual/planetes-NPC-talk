#ifndef EDAI_CONTEXT_TRACE_H
#define EDAI_CONTEXT_TRACE_H

#include "SchemaVersions.h"

#include <cstddef>
#include <cstdio>
#include <sstream>
#include <string>
#include <vector>

namespace edai {

enum class ContextSectionKind {
    SafetyHeader,
    Persona,
    PersonaState,
    LifeMemory,
    JsonInstruction,
    EmoteInstruction,
    Partner,
    GameContext,
    UserProfile,
    Emotion,
    HistorySummary,
    Lorebook,
    Relationship,
    Fact,
    Memory,
    ToolResult,
    References,
    SafetyFooter,
    Brevity,
    History,
    UserInput
};

enum class ContextPriority {
    Hard,
    High,
    Normal,
    Low
};

enum class ContextTrimReason {
    None,
    Empty,
    Disabled,
    Chitchat,
    ModuleBudget,
    GlobalBudget,
    HardCap
};

struct ContextSectionTrace {
    ContextSectionKind kind = ContextSectionKind::Persona;
    ContextPriority priority = ContextPriority::Normal;
    std::string source;
    int rawTokens = 0;
    int finalTokens = 0;
    int rawLines = 0;
    int finalLines = 0;
    bool included = false;
    ContextTrimReason trimReason = ContextTrimReason::None;

    bool truncated() const {
        return finalTokens < rawTokens || finalLines < rawLines;
    }
};

struct ContextTrace {
    static constexpr int kSchemaVersion = schema::kContextTrace;

    int nCtx = 0;
    int budgetTotal = 0;
    int budgetPersona = 0;
    int budgetMemory = 0;
    int budgetWindow = 0;
    int budgetKnowledge = 0;
    int promptTokens = 0;
    int inputTokens = 0;
    int trimmedEntries = 0;
    bool hardCap = false;
    std::vector<ContextSectionTrace> sections;

    const ContextSectionTrace* find(ContextSectionKind kind) const {
        for (std::size_t i = 0; i < sections.size(); ++i) {
            if (sections[i].kind == kind) {
                return &sections[i];
            }
        }
        return nullptr;
    }

    ContextSectionTrace* find(ContextSectionKind kind) {
        for (std::size_t i = 0; i < sections.size(); ++i) {
            if (sections[i].kind == kind) {
                return &sections[i];
            }
        }
        return nullptr;
    }
};

inline const char* contextSectionKindName(ContextSectionKind kind) {
    switch (kind) {
        case ContextSectionKind::SafetyHeader: return "SafetyHeader";
        case ContextSectionKind::Persona: return "Persona";
        case ContextSectionKind::PersonaState: return "PersonaState";
        case ContextSectionKind::LifeMemory: return "LifeMemory";
        case ContextSectionKind::JsonInstruction: return "JsonInstruction";
        case ContextSectionKind::EmoteInstruction: return "EmoteInstruction";
        case ContextSectionKind::Partner: return "Partner";
        case ContextSectionKind::GameContext: return "GameContext";
        case ContextSectionKind::UserProfile: return "UserProfile";
        case ContextSectionKind::Emotion: return "Emotion";
        case ContextSectionKind::HistorySummary: return "HistorySummary";
        case ContextSectionKind::Lorebook: return "Lorebook";
        case ContextSectionKind::Relationship: return "Relationship";
        case ContextSectionKind::Fact: return "Fact";
        case ContextSectionKind::Memory: return "Memory";
        case ContextSectionKind::ToolResult: return "ToolResult";
        case ContextSectionKind::References: return "References";
        case ContextSectionKind::SafetyFooter: return "SafetyFooter";
        case ContextSectionKind::Brevity: return "Brevity";
        case ContextSectionKind::History: return "History";
        case ContextSectionKind::UserInput: return "UserInput";
    }
    return "Unknown";
}

inline const char* contextPriorityName(ContextPriority priority) {
    switch (priority) {
        case ContextPriority::Hard: return "hard";
        case ContextPriority::High: return "high";
        case ContextPriority::Normal: return "normal";
        case ContextPriority::Low: return "low";
    }
    return "unknown";
}

// Higher rank means "harder to trim". Global budget fallback consumes the
// lowest ranks first.
inline int contextPriorityRank(ContextPriority priority) {
    switch (priority) {
        case ContextPriority::Low: return 0;
        case ContextPriority::Normal: return 1;
        case ContextPriority::High: return 2;
        case ContextPriority::Hard: return 3;
    }
    return -1;
}

inline const char* contextTrimReasonName(ContextTrimReason reason) {
    switch (reason) {
        case ContextTrimReason::None: return "none";
        case ContextTrimReason::Empty: return "empty";
        case ContextTrimReason::Disabled: return "disabled";
        case ContextTrimReason::Chitchat: return "chitchat";
        case ContextTrimReason::ModuleBudget: return "module_budget";
        case ContextTrimReason::GlobalBudget: return "global_budget";
        case ContextTrimReason::HardCap: return "hard_cap";
    }
    return "unknown";
}

inline std::string formatContextTrace(const ContextTrace& trace) {
    std::ostringstream out;
    out << "ContextTrace(schema=" << ContextTrace::kSchemaVersion
        << ", nCtx=" << trace.nCtx
        << ", budget=" << trace.budgetTotal
        << ", prompt=" << trace.promptTokens
        << ", input=" << trace.inputTokens
        << ", trimmed=" << trace.trimmedEntries
        << ", hardCap=" << (trace.hardCap ? "true" : "false") << ")\n";
    for (std::size_t i = 0; i < trace.sections.size(); ++i) {
        const ContextSectionTrace& section = trace.sections[i];
        out << "  [" << contextPriorityName(section.priority) << "] "
            << contextSectionKindName(section.kind)
            << " source=" << section.source
            << " tokens=" << section.rawTokens << "->" << section.finalTokens
            << " lines=" << section.rawLines << "->" << section.finalLines
            << " included=" << (section.included ? "true" : "false")
            << " reason=" << contextTrimReasonName(section.trimReason) << "\n";
    }
    return out.str();
}

inline std::string contextTraceJsonEscape(const std::string& text) {
    std::string out;
    out.reserve(text.size() + 8);
    for (std::size_t i = 0; i < text.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[7];
                    std::snprintf(buf, sizeof(buf), "\\u%04x",
                                  static_cast<unsigned int>(c));
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
                break;
        }
    }
    return out;
}

inline std::string contextTraceToJson(const ContextTrace& trace) {
    std::ostringstream out;
    out << "{\"schema\":" << ContextTrace::kSchemaVersion
        << ",\"nCtx\":" << trace.nCtx
        << ",\"budgetTotal\":" << trace.budgetTotal
        << ",\"budgetPersona\":" << trace.budgetPersona
        << ",\"budgetMemory\":" << trace.budgetMemory
        << ",\"budgetWindow\":" << trace.budgetWindow
        << ",\"budgetKnowledge\":" << trace.budgetKnowledge
        << ",\"promptTokens\":" << trace.promptTokens
        << ",\"inputTokens\":" << trace.inputTokens
        << ",\"trimmedEntries\":" << trace.trimmedEntries
        << ",\"hardCap\":" << (trace.hardCap ? "true" : "false")
        << ",\"sections\":[";
    for (std::size_t i = 0; i < trace.sections.size(); ++i) {
        const ContextSectionTrace& section = trace.sections[i];
        if (i != 0) {
            out << ",";
        }
        out << "{\"kind\":\"" << contextSectionKindName(section.kind)
            << "\",\"priority\":\"" << contextPriorityName(section.priority)
            << "\",\"source\":\"" << contextTraceJsonEscape(section.source)
            << "\",\"rawTokens\":" << section.rawTokens
            << ",\"finalTokens\":" << section.finalTokens
            << ",\"rawLines\":" << section.rawLines
            << ",\"finalLines\":" << section.finalLines
            << ",\"included\":" << (section.included ? "true" : "false")
            << ",\"truncated\":" << (section.truncated() ? "true" : "false")
            << ",\"trimReason\":\"" << contextTrimReasonName(section.trimReason)
            << "\"}";
    }
    out << "]}";
    return out.str();
}

}  // namespace edai

#endif
