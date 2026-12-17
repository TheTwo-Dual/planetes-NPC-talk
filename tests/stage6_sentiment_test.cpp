#include "SentimentAnalyzer.h"

#include <iostream>
#include <string>

namespace {

int g_failed = 0;

void expectEq(const char* name, const std::string& got, const std::string& expected) {
    if (got == expected) {
        std::cout << "[PASS] " << name << " -> " << got << "\n";
    } else {
        std::cout << "[FAIL] " << name << " got=[" << got << "] expected=[" << expected << "]\n";
        ++g_failed;
    }
}

}

int main() {
    SentimentAnalyzer analyzer;
    std::cout << "lexicon_size=" << analyzer.lexiconSize() << "\n";
    if (analyzer.lexiconSize() < 8) {
        std::cout << "[FAIL] lexicon too small\n";
        return 1;
    }

    expectEq("happy", analyzer.analyze("今天真开心"), "愉悦");
    expectEq("glad", analyzer.analyze("我很高兴见到你"), "愉悦");
    expectEq("angry", analyzer.analyze("这太糟糕了，我生气了"), "愤怒");
    expectEq("sad", analyzer.analyze("有点难过，挺失望的"), "悲伤");
    expectEq("fear", analyzer.analyze("我有点害怕"), "恐惧");
    expectEq("neutral", analyzer.analyze("今天天气怎么样"), "平静");
    expectEq("empty", analyzer.analyze(""), "平静");

    const std::string mixed = analyzer.analyze("开心开心，但也有点难过");
    std::cout << "mixed=[" << mixed << "]\n";
    if (mixed != "愉悦") {
        std::cout << "[FAIL] mixed should prefer 愉悦\n";
        ++g_failed;
    } else {
        std::cout << "[PASS] mixed_prefers_stronger_count\n";
    }

    if (g_failed != 0) {
        std::cout << "stage6 SentimentAnalyzer: FAIL count=" << g_failed << "\n";
        return 1;
    }
    std::cout << "stage6 SentimentAnalyzer: PASS\n";
    return 0;
}
