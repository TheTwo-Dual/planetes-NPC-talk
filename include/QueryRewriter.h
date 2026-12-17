#ifndef EDAI_QUERY_REWRITER_H
#define EDAI_QUERY_REWRITER_H

#include "ILlmEngine.h"
#include "KnowledgeBase.h"

#include <iosfwd>
#include <string>
#include <vector>

class QueryRewriter {
public:
    static const int kScoreThreshold = 3;

    struct SearchResult {
        std::vector<KnowledgeBase::Hit> hits;
        std::string originalQuery;
        std::string rewrittenQuery;
        bool rewritten;
        std::string raw;
        int originalTopScore;
    };

    QueryRewriter();
    explicit QueryRewriter(ILlmEngine* engine);

    void setEngine(ILlmEngine* engine);
    ILlmEngine* engine() const;

    static std::string buildPrompt(const std::string& userInput);
    static std::string parseKeywords(const std::string& text);
    static bool isPolluted(const std::string& keywords);
    std::string rewrite(const std::string& userInput) const;
    SearchResult search(const KnowledgeBase& knowledgeBase,
                        const std::string& userInput,
                        int topK = 3,
                        bool enableRewrite = true,
                        std::ostream* log = nullptr) const;

private:
    ILlmEngine* engine_;

    static std::string trim(const std::string& text);
    static std::string firstLine(const std::string& text);
    static void logLine(std::ostream* log, const std::string& text);
};

#endif
