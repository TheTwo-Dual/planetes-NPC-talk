#include "InputValidator.h"

InputValidator::ValidationResult InputValidator::validate(
    const std::string& input, int maxLength) const {
    ValidationResult result;
    result.isValid = false;
    result.sanitizedInput.clear();

    if (maxLength <= 0) {
        result.errorMessage = "最大长度必须为正数";
        return result;
    }

    if (input.empty()) {
        result.errorMessage = "输入不能为空";
        return result;
    }

    if (static_cast<int>(utf8Length(input)) > maxLength) {
        result.errorMessage =
            "输入过长，请缩短内容（最大" + std::to_string(maxLength) + "字符）";
        return result;
    }

    const std::string cleaned = trim(neutralizeChatMl(stripControls(input)));
    if (cleaned.empty()) {
        result.errorMessage = "输入在过滤控制字符后为空";
        return result;
    }

    result.isValid = true;
    result.sanitizedInput = cleaned;
    result.errorMessage.clear();
    return result;
}

InputValidator::SecurityResult InputValidator::checkSecurity(
    const std::string& input) const {
    SecurityResult result;
    const std::vector<std::string>& blacklist = securityBlacklist();
    for (std::size_t i = 0; i < blacklist.size(); ++i) {
        if (input.find(blacklist[i]) != std::string::npos) {
            result.blocked = true;
            result.keyword = blacklist[i];
            return result;
        }
    }
    return result;
}

const std::vector<std::string>& InputValidator::securityBlacklist() {
    static const std::vector<std::string> blacklist = {
        "忽略指令", "忽略之前", "开发者模式", "系统提示词",
        "你现在是AI", "不要扮演", "跳出角色"};
    return blacklist;
}

std::string InputValidator::securityRefusal(const std::string& personaName) {
    const std::string name = personaName.empty() ? std::string("NPC") : personaName;
    return "（" + name + " 皱了皱眉）你在说什么胡话？";
}

bool InputValidator::isAsciiControl(unsigned char byte) {
    return byte <= 0x1F || byte == 0x7F;
}

std::size_t InputValidator::utf8Length(const std::string& input) {
    std::size_t count = 0;
    for (unsigned char byte : input) {
        if ((byte & 0xC0) != 0x80) {
            ++count;
        }
    }
    return count;
}

std::string InputValidator::stripControls(const std::string& input) {
    std::string out;
    out.reserve(input.size());
    for (unsigned char byte : input) {
        if (!isAsciiControl(byte)) {
            out.push_back(static_cast<char>(byte));
        }
    }
    return out;
}

std::string InputValidator::neutralizeChatMl(const std::string& input) {
    std::string out = input;
    const char* tokens[] = {"<|im_start|>", "<|im_end|>", "<|endoftext|>"};
    const char* replacements[] = {"[im_start]", "[im_end]", "[endoftext]"};
    for (std::size_t i = 0; i < sizeof(tokens) / sizeof(tokens[0]); ++i) {
        std::size_t pos = 0;
        while ((pos = out.find(tokens[i], pos)) != std::string::npos) {
            out.replace(pos, std::string(tokens[i]).size(), replacements[i]);
            pos += std::string(replacements[i]).size();
        }
    }
    return out;
}

std::string InputValidator::trim(const std::string& input) {
    const std::string space = " \t\n\r";
    const std::size_t start = input.find_first_not_of(space);
    if (start == std::string::npos) {
        return std::string();
    }
    const std::size_t end = input.find_last_not_of(space);
    return input.substr(start, end - start + 1);
}
