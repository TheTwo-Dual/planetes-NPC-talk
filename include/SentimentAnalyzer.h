#ifndef EDAI_SENTIMENT_ANALYZER_H
#define EDAI_SENTIMENT_ANALYZER_H

#include <string>
#include <utility>
#include <vector>

class SentimentAnalyzer {
public:
    SentimentAnalyzer();

    std::string analyze(const std::string& input) const;
    int lexiconSize() const;

private:
    std::vector<std::pair<std::string, std::string>> lexicon_;

    void initLexicon();
    static int countOccurrences(const std::string& text, const std::string& needle);
};

#endif
