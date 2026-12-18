#ifndef EDAI_INPUT_VALIDATOR_H
#define EDAI_INPUT_VALIDATOR_H

#include <string>
#include <vector>

class InputValidator {
public:
    struct ValidationResult {
        bool isValid;
        std::string errorMessage;
        std::string sanitizedInput;
    };

    // Result of the C++ level (hard) jailbreak check.
    struct SecurityResult {
        bool blocked = false;
        std::string keyword;  // the blacklist keyword that matched, if any
    };

    ValidationResult validate(const std::string& input, int maxLength = 1000) const;

    // Hard intercept: returns blocked=true when the input matches the security
    // blacklist. Such input must never reach the LLM.
    SecurityResult checkSecurity(const std::string& input) const;

    static const std::vector<std::string>& securityBlacklist();

    // In-character refusal used when the hard intercept fires.
    static std::string securityRefusal(const std::string& personaName);

    // Replaces ChatML special tokens so untrusted text cannot close the
    // system block. Exposed for prompt builders that bypass validate().
    static std::string neutralizeChatMl(const std::string& input);

private:
    static bool isAsciiControl(unsigned char byte);
    static std::size_t utf8Length(const std::string& input);
    static std::string stripControls(const std::string& input);
    static std::string trim(const std::string& input);
};

#endif
