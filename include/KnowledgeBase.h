#ifndef EDAI_KNOWLEDGE_BASE_H
#define EDAI_KNOWLEDGE_BASE_H

#include "Tokenizer.h"

#include <set>
#include <string>
#include <unordered_map>
#include <vector>

class KnowledgeBase {
public:
    enum class Layer {
        Generic,
        World,
        Persona
    };

    struct Hit {
        std::string sentence;
        std::string source;
        int score;
        std::string layerLabel;
        double keywordScore = 0.0;
        double semanticScore = 0.0;
        double hybridScore = 0.0;
        std::string matchReason{};

        std::string displayText() const;
    };

    KnowledgeBase();

    bool loadFromFolder(const std::string& folderPath);
    bool loadWorld(const std::string& folderPath);
    bool loadPersonaKnowledge(const std::string& folderPath, const std::string& layerLabel);
    bool loadDocument(const std::string& filepath);
    void clear();
    void clearPersonaKnowledge();
    std::vector<Hit> search(const std::string& query, int topK = 3) const;
    bool lastSearchUsedCache() const;
    int invertedLookupCount() const;

    int documentCount() const;
    int sentenceCount() const;
    int indexedTokenCount() const;
    int worldSentenceCount() const;
    int personaSentenceCount() const;
    const std::string& personaLayerLabel() const;

    static std::string personaLabelFromName(const std::string& name);

private:
    struct SentenceRecord {
        std::string text;
        std::string source;
        std::unordered_map<std::string, int> termFreq;
        std::vector<float> embedding;
        Layer layer;
        std::string layerLabel;
        int weightNum;
        int weightDen;
    };

    Tokenizer tokenizer_;
    std::vector<SentenceRecord> sentences_;
    std::unordered_map<std::string, std::vector<int>> invertedIndex_;
    std::set<std::string> loadedFiles_;
    mutable std::string cachedQuery_;
    mutable int cachedTopK_;
    mutable std::vector<Hit> cachedHits_;
    mutable bool lastSearchUsedCache_;
    mutable int invertedLookupCount_;
    Layer pendingLayer_;
    std::string pendingLabel_;
    int pendingWeightNum_;
    int pendingWeightDen_;
    std::string personaLayerLabel_;

    static bool isSupportedFile(const std::string& path);
    static std::string readFile(const std::string& path);
    static std::vector<std::string> splitSentences(const std::string& text);
    static std::string trim(const std::string& text);
    static bool isMeaningfulToken(const std::string& token);
    static bool isBigramToken(const std::string& token);
    static int tokenWeight(const std::string& token);

    std::vector<std::string> extractIndexTokens(const std::string& text) const;
    void indexSentence(const std::string& sentence, const std::string& source);
    bool loadFromFolderWithLayer(const std::string& folderPath, Layer layer,
                                 const std::string& layerLabel, int weightNum, int weightDen);
    bool loadDocumentWithLayer(const std::string& filepath, Layer layer,
                               const std::string& layerLabel, int weightNum, int weightDen);
    void rebuildIndex();
    int scaledScore(int raw, int weightNum, int weightDen) const;
};

#endif
