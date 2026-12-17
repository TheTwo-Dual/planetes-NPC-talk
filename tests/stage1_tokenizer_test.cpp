#include "Tokenizer.h"

#include <iostream>
#include <string>
#include <vector>

namespace {

int g_failed = 0;

std::string joinTokens(const std::vector<std::string>& tokens) {
    std::string out;
    for (std::size_t i = 0; i < tokens.size(); ++i) {
        if (i > 0) {
            out += "/";
        }
        out += tokens[i];
    }
    return out;
}

void expectEq(const char* name, const std::vector<std::string>& got,
              const std::vector<std::string>& expected) {
    if (got == expected) {
        std::cout << "[PASS] " << name << "\n";
    } else {
        std::cout << "[FAIL] " << name << " got=[" << joinTokens(got)
                  << "] expected=[" << joinTokens(expected) << "]\n";
        ++g_failed;
    }
}

}

int main() {
    Tokenizer tokenizer;
    const std::string input = "今天天气怎么样";
    Tokenizer::Result result = tokenizer.tokenize(input);

    std::cout << "input=[" << input << "]\n";
    std::cout << "unigrams=[" << joinTokens(result.unigrams) << "]\n";
    std::cout << "bigrams=[" << joinTokens(result.bigrams) << "]\n";
    std::cout << "all=[" << joinTokens(result.allTokens) << "]\n";

    const std::vector<std::string> expectedUnigrams = {
        "今", "天", "天", "气", "怎", "么", "样"
    };
    const std::vector<std::string> expectedBigrams = {
        "今天", "天天", "天气", "气怎", "怎么", "么样"
    };
    std::vector<std::string> expectedAll = expectedUnigrams;
    expectedAll.insert(expectedAll.end(), expectedBigrams.begin(), expectedBigrams.end());

    expectEq("unigrams", result.unigrams, expectedUnigrams);
    expectEq("bigrams", result.bigrams, expectedBigrams);
    expectEq("all_tokens", result.allTokens, expectedAll);

    Tokenizer::Result mixed = tokenizer.tokenize("AI今天OK");
    std::cout << "mixed all=[" << joinTokens(mixed.allTokens) << "]\n";
    const std::vector<std::string> expectedMixed = {"AI", "今", "天", "OK", "今天"};
    expectEq("mixed_ascii_cjk", mixed.allTokens, expectedMixed);

    Tokenizer::Result empty = tokenizer.tokenize("");
    expectEq("empty_input", empty.allTokens, {});

    if (g_failed != 0) {
        std::cout << "stage1 Tokenizer: FAIL count=" << g_failed << "\n";
        return 1;
    }
    std::cout << "stage1 Tokenizer: PASS\n";
    return 0;
}
