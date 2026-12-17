#include "Tokenizer.h"

std::size_t Tokenizer::tokenizeCallCount_ = 0;

std::size_t Tokenizer::tokenizeCallCount() {
    return tokenizeCallCount_;
}

void Tokenizer::resetTokenizeCallCount() {
    tokenizeCallCount_ = 0;
}

Tokenizer::Result Tokenizer::tokenize(const std::string& text) const {
    ++tokenizeCallCount_;
    Result result;
    const std::vector<CodePoint> points = decodeUtf8(text);

    std::vector<std::string> cjkRun;
    std::string asciiRun;

    auto flushCjk = [&]() {
        if (cjkRun.empty()) {
            return;
        }
        for (const std::string& ch : cjkRun) {
            result.unigrams.push_back(ch);
        }
        for (std::size_t i = 0; i + 1 < cjkRun.size(); ++i) {
            result.bigrams.push_back(cjkRun[i] + cjkRun[i + 1]);
        }
        cjkRun.clear();
    };

    auto flushAscii = [&]() {
        if (asciiRun.empty()) {
            return;
        }
        result.unigrams.push_back(asciiRun);
        asciiRun.clear();
    };

    for (const CodePoint& cp : points) {
        if (isWhitespace(cp.value)) {
            flushCjk();
            flushAscii();
            continue;
        }
        if (isCjkUnified(cp.value)) {
            flushAscii();
            cjkRun.push_back(cp.utf8);
            continue;
        }
        if (isAsciiAlnum(cp.value)) {
            flushCjk();
            asciiRun.push_back(static_cast<char>(cp.value));
            continue;
        }
        flushCjk();
        flushAscii();
    }
    flushCjk();
    flushAscii();

    result.allTokens.reserve(result.unigrams.size() + result.bigrams.size());
    result.allTokens.insert(result.allTokens.end(), result.unigrams.begin(), result.unigrams.end());
    result.allTokens.insert(result.allTokens.end(), result.bigrams.begin(), result.bigrams.end());
    return result;
}

std::vector<std::string> Tokenizer::splitUtf8Chars(const std::string& text) {
    std::vector<std::string> chars;
    const std::vector<CodePoint> points = decodeUtf8(text);
    chars.reserve(points.size());
    for (const CodePoint& cp : points) {
        chars.push_back(cp.utf8);
    }
    return chars;
}

bool Tokenizer::isUtf8Continuation(unsigned char byte) {
    return (byte & 0xC0) == 0x80;
}

std::vector<Tokenizer::CodePoint> Tokenizer::decodeUtf8(const std::string& text) {
    std::vector<CodePoint> points;
    const std::size_t n = text.size();
    std::size_t i = 0;
    while (i < n) {
        const unsigned char b0 = static_cast<unsigned char>(text[i]);
        CodePoint cp;
        if (b0 < 0x80) {
            cp.value = b0;
            cp.utf8.assign(1, static_cast<char>(b0));
            points.push_back(cp);
            ++i;
            continue;
        }

        int need = 0;
        unsigned int value = 0;
        if ((b0 & 0xE0) == 0xC0) {
            need = 1;
            value = b0 & 0x1F;
        } else if ((b0 & 0xF0) == 0xE0) {
            need = 2;
            value = b0 & 0x0F;
        } else if ((b0 & 0xF8) == 0xF0) {
            need = 3;
            value = b0 & 0x07;
        } else {
            ++i;
            continue;
        }

        if (i + static_cast<std::size_t>(need) >= n) {
            break;
        }

        bool ok = true;
        for (int k = 1; k <= need; ++k) {
            const unsigned char bx = static_cast<unsigned char>(text[i + static_cast<std::size_t>(k)]);
            if (!isUtf8Continuation(bx)) {
                ok = false;
                break;
            }
            value = (value << 6) | (bx & 0x3F);
        }
        if (!ok) {
            ++i;
            continue;
        }

        cp.value = value;
        cp.utf8 = text.substr(i, static_cast<std::size_t>(need) + 1);
        points.push_back(cp);
        i += static_cast<std::size_t>(need) + 1;
    }
    return points;
}

bool Tokenizer::isCjkUnified(unsigned int cp) {
    return (cp >= 0x4E00 && cp <= 0x9FFF) ||
           (cp >= 0x3400 && cp <= 0x4DBF) ||
           (cp >= 0xF900 && cp <= 0xFAFF);
}

bool Tokenizer::isAsciiAlnum(unsigned int cp) {
    return (cp >= '0' && cp <= '9') ||
           (cp >= 'A' && cp <= 'Z') ||
           (cp >= 'a' && cp <= 'z');
}

bool Tokenizer::isWhitespace(unsigned int cp) {
    return cp == ' ' || cp == '\t' || cp == '\n' || cp == '\r' ||
           cp == 0x3000;
}
