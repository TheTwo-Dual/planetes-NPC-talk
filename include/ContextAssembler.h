#ifndef EDAI_CONTEXT_ASSEMBLER_H
#define EDAI_CONTEXT_ASSEMBLER_H

#include "ContextTrace.h"

#include <string>
#include <vector>

namespace edai {

// One typed prompt block. The assembler owns only layout; callers still own
// the text and the trimming policy.
struct ContextBlock {
    ContextSectionKind kind = ContextSectionKind::Persona;
    ContextPriority priority = ContextPriority::Normal;
    std::string source;
    std::string text;
    std::string prefix;
    std::string suffix = "\n";
    // Persona and partner are part of the system skeleton even when empty;
    // their newline is observable in the prompt.
    bool emitWhenEmpty = false;
};

struct ContextAssemblyInput {
    std::vector<ContextBlock> systemBlocks;
    std::string history;
    std::string userInput;
    bool jsonMode = false;
};

class ContextAssembler {
public:
    static std::string renderSystemBlocks(const std::vector<ContextBlock>& blocks);

    // Builds the ChatML prompt from typed blocks. The envelope and the JSON
    // reminder/few-shot are fixed here so PromptBuilder cannot drift.
    static std::string assemble(const ContextAssemblyInput& input);

    static const char* jsonReminder();
    static const char* fewShot();
};

}  // namespace edai

#endif
