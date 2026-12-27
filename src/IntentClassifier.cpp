#include "IntentClassifier.h"

#include "ActionParser.h"
#include "InputValidator.h"
#include "MemoryBank.h"

IntentClassifier::IntentClassifier() : engine_(nullptr) {}

IntentClassifier::IntentClassifier(ILlmEngine* engine) : engine_(engine) {}

void IntentClassifier::setEngine(ILlmEngine* engine) {
    engine_ = engine;
}

ILlmEngine* IntentClassifier::engine() const {
    return engine_;
}

std::string IntentClassifier::buildPrompt(const std::string& userInput) {
    return "<|im_start|>system\n"
           "判断玩家是否需要触发工具。只输出下面四种结果之一，不要解释：\n"
           "NONE\n"
           "{\"action\":\"search_memory\",\"query\":\"检索关键词\"}\n"
           "{\"action\":\"add_item\",\"item\":\"物品名\"}\n"
           "{\"action\":\"start_quest\",\"quest\":\"任务名\"}\n"
           "不需要工具时输出 NONE；需要工具时只输出一个 JSON 对象，字段值不能为空。\n"
           "<|im_end|>\n"
           "<|im_start|>user\n" +
           InputValidator::neutralizeChatMl(userInput) +
           "\n<|im_end|>\n"
           "<|im_start|>assistant\n";
}

IntentClassifier::Result IntentClassifier::noneResult(const std::string& raw) {
    Result result;
    result.kind = Kind::None;
    result.found = false;
    result.raw = raw;
    return result;
}

std::string IntentClassifier::trim(const std::string& text) {
    const std::string space = " \t\r\n";
    const std::size_t start = text.find_first_not_of(space);
    if (start == std::string::npos) {
        return std::string();
    }
    const std::size_t end = text.find_last_not_of(space);
    return text.substr(start, end - start + 1);
}

IntentClassifier::Result IntentClassifier::parseOutput(const std::string& text) {
    const std::string raw = trim(text);
    if (raw.empty()) {
        return noneResult(raw);
    }

    const ActionParser::ToolCall quest = ActionParser::parseStartQuest(raw);
    if (quest.found && !quest.item.empty()) {
        Result result;
        result.kind = Kind::StartQuest;
        result.action = "start_quest";
        result.argument = quest.item;
        result.raw = raw;
        result.found = true;
        return result;
    }

    const ActionParser::ToolCall item = ActionParser::parseAddItem(raw);
    if (item.found && !item.item.empty()) {
        Result result;
        result.kind = Kind::AddItem;
        result.action = "add_item";
        result.argument = item.item;
        result.raw = raw;
        result.found = true;
        return result;
    }

    const MemoryBank::ToolCall memory = MemoryBank::parseSearchMemory(raw);
    if (memory.found && !memory.query.empty()) {
        Result result;
        result.kind = Kind::SearchMemory;
        result.action = "search_memory";
        result.argument = memory.query;
        result.raw = raw;
        result.found = true;
        return result;
    }

    return noneResult(raw);
}

IntentClassifier::Result IntentClassifier::classify(const std::string& userInput) const {
    if (engine_ == nullptr || !engine_->isReady()) {
        return noneResult(std::string());
    }
    const std::string prompt = buildPrompt(userInput);
    const std::string output = engine_->generateAuxiliary(prompt);
    return parseOutput(output);
}
