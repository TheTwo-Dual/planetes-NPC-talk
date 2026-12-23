#ifndef EDAI_TEXT_SIMILARITY_H
#define EDAI_TEXT_SIMILARITY_H

#include <cstddef>
#include <string>
#include <vector>

namespace edai {

struct HybridTextScore {
    double keyword = 0.0;
    double semantic = 0.0;
    double hybrid = 0.0;
    std::string reason;
};

class TextSimilarity {
public:
    static constexpr std::size_t kEmbeddingDims = 256;
    static constexpr double kSemanticCandidateThreshold = 0.28;
    static constexpr double kKeywordWeight = 0.65;
    static constexpr double kSemanticWeight = 0.35;

    // Deterministic local embedding: hashed CJK/ASCII n-grams plus a small
    // concept alias table. It is intentionally model-free so Mock mode and
    // offline builds get stable semantic recall.
    static std::vector<float> embed(const std::string& text);
    static double cosine(const std::vector<float>& left,
                         const std::vector<float>& right);
    static HybridTextScore combine(int keywordScore, int maxKeywordScore,
                                   double semantic);
};

}  // namespace edai

#endif
