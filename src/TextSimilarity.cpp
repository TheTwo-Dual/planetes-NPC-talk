#include "TextSimilarity.h"

#include "Tokenizer.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <sstream>
#include <utility>

namespace edai {
namespace {

std::string lowerAscii(const std::string& text) {
    std::string out = text;
    for (char& ch : out) {
        const unsigned char byte = static_cast<unsigned char>(ch);
        if (byte < 0x80) {
            ch = static_cast<char>(std::tolower(byte));
        }
    }
    return out;
}

const std::vector<std::pair<std::string, std::string>>& conceptAliases() {
    static const std::vector<std::pair<std::string, std::string>> kAliases = {
        {"火怪", "火 怪物 火焰"},
        {"火属性", "火 属性"},
        {"火焰", "火"},
        {"fire", "火"},
        {"flame", "火"},
        {"怪物", "怪物 敌人"},
        {"monster", "怪物"},
        {"弱点", "弱点 怕"},
        {"weakness", "弱点"},
        {"剑", "剑 武器"},
        {"sword", "剑"},
        {"blade", "剑"},
        {"weapon", "武器"},
        {"苹果", "苹果 水果"},
        {"apple", "苹果"},
        {"fruit", "水果"},
        {"雨", "雨 下雨"},
        {"rain", "雨"},
        {"村长", "村长 首领"},
        {"mayor", "村长"},
        {"铁匠", "铁匠 工匠"},
        {"smith", "铁匠"},
        {"魔法", "魔法 法术"},
        {"magic", "魔法"},
        {"碎星", "碎星 剑"},
        {"守夜", "守夜 夜间 值班"},
        {"night", "夜"},
        {"水", "水 怕水"},
        {"water", "水"},
    };
    return kAliases;
}

std::uint64_t hashFeature(const std::string& feature) {
    std::uint64_t hash = 1469598103934665603ULL;
    for (unsigned char byte : feature) {
        hash ^= static_cast<std::uint64_t>(byte);
        hash *= 1099511628211ULL;
    }
    return hash;
}

void addFeature(std::vector<float>* vector, const std::string& feature, float weight) {
    if (vector == nullptr || feature.empty()) {
        return;
    }
    const std::uint64_t hash = hashFeature(feature);
    const std::size_t index = static_cast<std::size_t>(hash % vector->size());
    const float sign = ((hash >> 63) != 0) ? -1.0f : 1.0f;
    (*vector)[index] += sign * weight;
}

void normalize(std::vector<float>* vector) {
    if (vector == nullptr) {
        return;
    }
    double norm = 0.0;
    for (float value : *vector) {
        norm += static_cast<double>(value) * static_cast<double>(value);
    }
    if (norm <= 0.0) {
        return;
    }
    const float scale = static_cast<float>(1.0 / std::sqrt(norm));
    for (float& value : *vector) {
        value *= scale;
    }
}

std::string formatDouble(double value) {
    std::ostringstream oss;
    oss.setf(std::ios::fixed);
    oss.precision(2);
    oss << value;
    return oss.str();
}

}  // namespace

std::vector<float> TextSimilarity::embed(const std::string& text) {
    std::vector<float> vector(kEmbeddingDims, 0.0f);
    if (text.empty()) {
        return vector;
    }
    const std::string lowered = lowerAscii(text);
    Tokenizer tokenizer;
    const Tokenizer::Result base = tokenizer.tokenize(lowered);
    for (const std::string& token : base.unigrams) {
        addFeature(&vector, "u:" + token, 1.0f);
    }
    for (const std::string& token : base.bigrams) {
        addFeature(&vector, "b:" + token, 1.5f);
    }

    for (const auto& alias : conceptAliases()) {
        if (lowered.find(alias.first) == std::string::npos) {
            continue;
        }
        const Tokenizer::Result expanded = tokenizer.tokenize(alias.second);
        for (const std::string& token : expanded.unigrams) {
            addFeature(&vector, "u:" + token, 1.2f);
        }
        for (const std::string& token : expanded.bigrams) {
            addFeature(&vector, "b:" + token, 1.2f);
        }
    }
    normalize(&vector);
    return vector;
}

double TextSimilarity::cosine(const std::vector<float>& left,
                              const std::vector<float>& right) {
    if (left.empty() || right.empty() || left.size() != right.size()) {
        return 0.0;
    }
    double dot = 0.0;
    double leftNorm = 0.0;
    double rightNorm = 0.0;
    for (std::size_t i = 0; i < left.size(); ++i) {
        dot += static_cast<double>(left[i]) * static_cast<double>(right[i]);
        leftNorm += static_cast<double>(left[i]) * static_cast<double>(left[i]);
        rightNorm += static_cast<double>(right[i]) * static_cast<double>(right[i]);
    }
    if (leftNorm <= 0.0 || rightNorm <= 0.0) {
        return 0.0;
    }
    const double similarity = dot / std::sqrt(leftNorm * rightNorm);
    return std::max(-1.0, std::min(1.0, similarity));
}

HybridTextScore TextSimilarity::combine(int keywordScore, int maxKeywordScore,
                                        double semantic) {
    HybridTextScore score;
    score.keyword = maxKeywordScore > 0
                        ? std::max(0.0, std::min(1.0,
                              static_cast<double>(keywordScore) /
                                  static_cast<double>(maxKeywordScore)))
                        : 0.0;
    score.semantic = std::max(0.0, std::min(1.0, semantic));
    if (score.keyword <= 0.0 &&
        score.semantic < kSemanticCandidateThreshold) {
        score.reason = "none";
        return score;
    }
    score.hybrid = kKeywordWeight * score.keyword +
                   kSemanticWeight * score.semantic;
    if (score.keyword > 0.0 &&
        score.semantic >= kSemanticCandidateThreshold) {
        score.reason = "keyword+vector";
    } else if (score.keyword > 0.0) {
        score.reason = "keyword";
    } else {
        score.reason = "vector";
    }
    score.reason += " (keyword=" + formatDouble(score.keyword) +
                    ", vector=" + formatDouble(score.semantic) +
                    ", hybrid=" + formatDouble(score.hybrid) + ")";
    return score;
}

}  // namespace edai
