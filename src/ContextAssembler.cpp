#include "ContextAssembler.h"

#include <sstream>

namespace edai {

const char* ContextAssembler::jsonReminder() {
    return "最后确认：只输出一个 JSON 对象。\n";
}

const char* ContextAssembler::fewShot() {
    return "<|im_start|>user\n你好\n<|im_end|>\n"
           "<|im_start|>assistant\n"
           "{\"action\":\"挥手\",\"dialogue\":\"你好，孩子。\","
           "\"emotion\":\"平静\"}\n"
           "<|im_end|>\n";
}

std::string ContextAssembler::renderSystemBlocks(
    const std::vector<ContextBlock>& blocks) {
    std::string out;
    for (std::size_t i = 0; i < blocks.size(); ++i) {
        const ContextBlock& block = blocks[i];
        if (block.text.empty() && !block.emitWhenEmpty) {
            continue;
        }
        out += block.prefix;
        out += block.text;
        out += block.suffix;
    }
    return out;
}

std::string ContextAssembler::assemble(const ContextAssemblyInput& input) {
    std::ostringstream oss;
    oss << "<|im_start|>system\n";
    oss << renderSystemBlocks(input.systemBlocks);
    if (input.jsonMode) {
        oss << jsonReminder();
    }
    oss << "<|im_end|>\n";
    if (input.jsonMode && input.history.empty()) {
        oss << fewShot();
    }
    if (!input.history.empty()) {
        oss << input.history;
    }
    oss << "<|im_start|>user\n" << input.userInput << "\n<|im_end|>\n"
        << "<|im_start|>assistant\n";
    return oss.str();
}

}  // namespace edai
