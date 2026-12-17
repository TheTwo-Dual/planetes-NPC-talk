#include "SentimentAnalyzer.h"

#include <map>

SentimentAnalyzer::SentimentAnalyzer() {
    initLexicon();
}

void SentimentAnalyzer::initLexicon() {
    lexicon_.clear();
    lexicon_.push_back(std::make_pair(std::string("开心"), std::string("愉悦")));
    lexicon_.push_back(std::make_pair(std::string("高兴"), std::string("愉悦")));
    lexicon_.push_back(std::make_pair(std::string("快乐"), std::string("愉悦")));
    lexicon_.push_back(std::make_pair(std::string("喜欢"), std::string("愉悦")));
    lexicon_.push_back(std::make_pair(std::string("哈哈"), std::string("愉悦")));
    lexicon_.push_back(std::make_pair(std::string("太棒"), std::string("愉悦")));
    lexicon_.push_back(std::make_pair(std::string("不错"), std::string("愉悦")));
    lexicon_.push_back(std::make_pair(std::string("生气"), std::string("愤怒")));
    lexicon_.push_back(std::make_pair(std::string("糟糕"), std::string("愤怒")));
    lexicon_.push_back(std::make_pair(std::string("讨厌"), std::string("愤怒")));
    lexicon_.push_back(std::make_pair(std::string("愤怒"), std::string("愤怒")));
    lexicon_.push_back(std::make_pair(std::string("烦死"), std::string("愤怒")));
    lexicon_.push_back(std::make_pair(std::string("气死"), std::string("愤怒")));
    lexicon_.push_back(std::make_pair(std::string("难过"), std::string("悲伤")));
    lexicon_.push_back(std::make_pair(std::string("失望"), std::string("悲伤")));
    lexicon_.push_back(std::make_pair(std::string("伤心"), std::string("悲伤")));
    lexicon_.push_back(std::make_pair(std::string("哭"), std::string("悲伤")));
    lexicon_.push_back(std::make_pair(std::string("郁闷"), std::string("悲伤")));
    lexicon_.push_back(std::make_pair(std::string("害怕"), std::string("恐惧")));
    lexicon_.push_back(std::make_pair(std::string("吓人"), std::string("恐惧")));
    lexicon_.push_back(std::make_pair(std::string("担心"), std::string("恐惧")));
}

std::string SentimentAnalyzer::analyze(const std::string& input) const {
    if (input.empty() || lexicon_.empty()) {
        return "平静";
    }

    std::map<std::string, int> scores;
    for (std::size_t i = 0; i < lexicon_.size(); ++i) {
        const int hits = countOccurrences(input, lexicon_[i].first);
        if (hits > 0) {
            scores[lexicon_[i].second] += hits;
        }
    }
    if (scores.empty()) {
        return "平静";
    }

    std::string best = "平静";
    int bestScore = 0;
    for (std::map<std::string, int>::const_iterator it = scores.begin();
         it != scores.end(); ++it) {
        if (it->second > bestScore) {
            bestScore = it->second;
            best = it->first;
        }
    }
    return best;
}

int SentimentAnalyzer::lexiconSize() const {
    return static_cast<int>(lexicon_.size());
}

int SentimentAnalyzer::countOccurrences(const std::string& text, const std::string& needle) {
    if (needle.empty()) {
        return 0;
    }
    int count = 0;
    std::size_t pos = 0;
    while ((pos = text.find(needle, pos)) != std::string::npos) {
        ++count;
        pos += needle.size();
    }
    return count;
}
