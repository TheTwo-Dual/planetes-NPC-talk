#ifndef EDAI_TOKENIZER_H
#define EDAI_TOKENIZER_H

#include <cstddef>
#include <string>
#include <vector>

class Tokenizer {
public:
    struct Result {
        std::vector<std::string> unigrams;
        std::vector<std::string> bigrams;
        std::vector<std::string> allTokens;
    };

    Result tokenize(const std::string& text) const;
    static std::vector<std::string> splitUtf8Chars(const std::string& text);
    static std::size_t tokenizeCallCount();
    static void resetTokenizeCallCount();

private:
    static std::size_t tokenizeCallCount_;
    struct CodePoint {
        std::string utf8;
        unsigned int value;
    };

    static std::vector<CodePoint> decodeUtf8(const std::string& text);
    static bool isUtf8Continuation(unsigned char byte);
    static bool isCjkUnified(unsigned int cp);
    static bool isAsciiAlnum(unsigned int cp);
    static bool isWhitespace(unsigned int cp);
};

#endif
