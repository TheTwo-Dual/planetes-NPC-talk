#include "KnowledgeBase.h"

#include "TextSimilarity.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>
#include <filesystem>
#include <set>
#include <unordered_map>

namespace fs = std::filesystem;

namespace {

bool isAsciiPunctuationOrSpace(unsigned char byte) {
    return byte < 0x80 && (std::ispunct(static_cast<unsigned char>(byte)) != 0 ||
                           std::isspace(static_cast<unsigned char>(byte)) != 0);
}

bool containsAlnumOrCjk(const std::string& token) {
    const std::size_t n = token.size();
    std::size_t i = 0;
    while (i < n) {
        const unsigned char b0 = static_cast<unsigned char>(token[i]);
        if (b0 < 0x80) {
            if (std::isalnum(b0) != 0) {
                return true;
            }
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
            const unsigned char bx = static_cast<unsigned char>(token[i + static_cast<std::size_t>(k)]);
            if ((bx & 0xC0) != 0x80) {
                ok = false;
                break;
            }
            value = (value << 6) | (bx & 0x3F);
        }
        if (!ok) {
            ++i;
            continue;
        }
        if ((value >= 0x4E00 && value <= 0x9FFF) ||
            (value >= 0x3400 && value <= 0x4DBF) ||
            (value >= 0xF900 && value <= 0xFAFF) ||
            (value >= '0' && value <= '9') ||
            (value >= 'A' && value <= 'Z') ||
            (value >= 'a' && value <= 'z')) {
            return true;
        }
        i += static_cast<std::size_t>(need) + 1;
    }
    return false;
}

const std::set<std::string>& stopTokens() {
    static const std::set<std::string> kStop = {
        "的", "了", "吗", "呢", "啊", "吧", "着", "过", "和", "与", "或",
        "在", "是", "也", "就", "都", "很", "还", "又", "但", "而",
        "a", "an", "the", "is", "are", "to", "of", "and", "or"
    };
    return kStop;
}

}

KnowledgeBase::KnowledgeBase()
    : cachedTopK_(0),
      lastSearchUsedCache_(false),
      invertedLookupCount_(0),
      pendingLayer_(Layer::Generic),
      pendingLabel_(),
      pendingWeightNum_(2),
      pendingWeightDen_(2) {}

bool KnowledgeBase::loadFromFolder(const std::string& folderPath) {
    return loadFromFolderWithLayer(folderPath, Layer::Generic, std::string(), 2, 2);
}

bool KnowledgeBase::loadWorld(const std::string& folderPath) {
    return loadFromFolderWithLayer(folderPath, Layer::World, "世界常识", 2, 2);
}

bool KnowledgeBase::loadPersonaKnowledge(const std::string& folderPath,
                                         const std::string& layerLabel) {
    const std::string label =
        layerLabel.empty() ? std::string("角色常识") : layerLabel;
    return loadFromFolderWithLayer(folderPath, Layer::Persona, label, 3, 2);
}

bool KnowledgeBase::loadDocument(const std::string& filepath) {
    return loadDocumentWithLayer(filepath, pendingLayer_, pendingLabel_,
                                 pendingWeightNum_, pendingWeightDen_);
}

void KnowledgeBase::clear() {
    sentences_.clear();
    invertedIndex_.clear();
    loadedFiles_.clear();
    personaLayerLabel_.clear();
    cachedQuery_.clear();
    cachedHits_.clear();
    cachedTopK_ = 0;
    lastSearchUsedCache_ = false;
    invertedLookupCount_ = 0;
}

void KnowledgeBase::clearPersonaKnowledge() {
    std::vector<SentenceRecord> kept;
    kept.reserve(sentences_.size());
    for (std::size_t i = 0; i < sentences_.size(); ++i) {
        if (sentences_[i].layer != Layer::Persona) {
            kept.push_back(sentences_[i]);
        } else {
            loadedFiles_.erase(sentences_[i].source);
        }
    }
    sentences_.swap(kept);
    personaLayerLabel_.clear();
    cachedQuery_.clear();
    cachedHits_.clear();
    cachedTopK_ = 0;
    lastSearchUsedCache_ = false;
    rebuildIndex();
}

std::string KnowledgeBase::Hit::displayText() const {
    if (layerLabel.empty()) {
        return sentence;
    }
    return "[" + layerLabel + "] " + sentence;
}

bool KnowledgeBase::lastSearchUsedCache() const {
    return lastSearchUsedCache_;
}

int KnowledgeBase::invertedLookupCount() const {
    return invertedLookupCount_;
}

std::vector<KnowledgeBase::Hit> KnowledgeBase::search(
    const std::string& query, int topK) const {
    std::vector<Hit> hits;
    lastSearchUsedCache_ = false;
    if (topK <= 0 || query.empty() || sentences_.empty()) {
        return hits;
    }
    if (query == cachedQuery_ && topK == cachedTopK_) {
        lastSearchUsedCache_ = true;
        return cachedHits_;
    }

    const std::vector<std::string> tokens = extractIndexTokens(query);
    if (tokens.empty()) {
        return hits;
    }

    invertedLookupCount_ = 0;
    std::unordered_map<int, int> scores;
    int maxRawScore = 0;
    for (const std::string& token : tokens) {
        ++invertedLookupCount_;
        const auto it = invertedIndex_.find(token);
        if (it == invertedIndex_.end()) {
            continue;
        }
        const int weight = tokenWeight(token);
        for (int sentenceId : it->second) {
            const auto freqIt = sentences_[static_cast<std::size_t>(sentenceId)].termFreq.find(token);
            const int tf = (freqIt == sentences_[static_cast<std::size_t>(sentenceId)].termFreq.end())
                               ? 1
                               : freqIt->second;
            const int contribution = scaledScore(
                tf * weight,
                sentences_[static_cast<std::size_t>(sentenceId)].weightNum,
                sentences_[static_cast<std::size_t>(sentenceId)].weightDen);
            scores[sentenceId] += contribution;
            maxRawScore = std::max(maxRawScore, scores[sentenceId]);
        }
    }

    const std::vector<float> queryEmbedding = edai::TextSimilarity::embed(query);
    std::set<int> candidates;
    for (const auto& entry : scores) {
        if (entry.second > 0) {
            candidates.insert(entry.first);
        }
    }
    for (std::size_t i = 0; i < sentences_.size(); ++i) {
        const double semantic = edai::TextSimilarity::cosine(
            queryEmbedding, sentences_[i].embedding);
        if (semantic >= edai::TextSimilarity::kSemanticCandidateThreshold) {
            candidates.insert(static_cast<int>(i));
        }
    }
    if (candidates.empty()) {
        return hits;
    }

    struct RankedHit {
        int sentenceId;
        int rawScore;
        double semantic;
        edai::HybridTextScore hybrid;
    };
    std::vector<RankedHit> ranked;
    ranked.reserve(candidates.size());
    for (int sentenceId : candidates) {
        const auto scoreIt = scores.find(sentenceId);
        const int raw = scoreIt == scores.end() ? 0 : scoreIt->second;
        const double semantic = edai::TextSimilarity::cosine(
            queryEmbedding, sentences_[static_cast<std::size_t>(sentenceId)].embedding);
        const edai::HybridTextScore hybrid =
            edai::TextSimilarity::combine(raw, maxRawScore, semantic);
        if (hybrid.hybrid <= 0.0) {
            continue;
        }
        ranked.push_back({sentenceId, raw, semantic, hybrid});
    }
    std::sort(ranked.begin(), ranked.end(),
              [](const RankedHit& a, const RankedHit& b) {
                  if (a.hybrid.hybrid != b.hybrid.hybrid) {
                      return a.hybrid.hybrid > b.hybrid.hybrid;
                  }
                  if (a.rawScore != b.rawScore) {
                      return a.rawScore > b.rawScore;
                  }
                  return a.sentenceId < b.sentenceId;
              });

    const int limit = std::min(topK, static_cast<int>(ranked.size()));
    hits.reserve(static_cast<std::size_t>(limit));
    for (int i = 0; i < limit; ++i) {
        Hit hit;
        const SentenceRecord& rec =
            sentences_[static_cast<std::size_t>(ranked[static_cast<std::size_t>(i)].sentenceId)];
        hit.sentence = rec.text;
        hit.source = rec.source;
        hit.score = ranked[static_cast<std::size_t>(i)].rawScore;
        hit.layerLabel = rec.layerLabel;
        hit.keywordScore = ranked[static_cast<std::size_t>(i)].hybrid.keyword;
        hit.semanticScore = ranked[static_cast<std::size_t>(i)].semantic;
        hit.hybridScore = ranked[static_cast<std::size_t>(i)].hybrid.hybrid;
        hit.matchReason = ranked[static_cast<std::size_t>(i)].hybrid.reason;
        hits.push_back(hit);
    }
    cachedQuery_ = query;
    cachedTopK_ = topK;
    cachedHits_ = hits;
    return hits;
}

int KnowledgeBase::documentCount() const {
    return static_cast<int>(loadedFiles_.size());
}

int KnowledgeBase::sentenceCount() const {
    return static_cast<int>(sentences_.size());
}

int KnowledgeBase::indexedTokenCount() const {
    return static_cast<int>(invertedIndex_.size());
}

int KnowledgeBase::worldSentenceCount() const {
    int n = 0;
    for (std::size_t i = 0; i < sentences_.size(); ++i) {
        if (sentences_[i].layer == Layer::World) {
            ++n;
        }
    }
    return n;
}

int KnowledgeBase::personaSentenceCount() const {
    int n = 0;
    for (std::size_t i = 0; i < sentences_.size(); ++i) {
        if (sentences_[i].layer == Layer::Persona) {
            ++n;
        }
    }
    return n;
}

const std::string& KnowledgeBase::personaLayerLabel() const {
    return personaLayerLabel_;
}

std::string KnowledgeBase::personaLabelFromName(const std::string& name) {
    if (name.empty()) {
        return "角色常识";
    }
    if (name.find("铁匠") != std::string::npos) {
        return "铁匠常识";
    }
    if (name.find("村长") != std::string::npos) {
        return "村长常识";
    }
    return name + "常识";
}

bool KnowledgeBase::isSupportedFile(const std::string& path) {
    const std::string ext = fs::path(path).extension().string();
    std::string lower = ext;
    for (char& ch : lower) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return lower == ".txt" || lower == ".md";
}

std::string KnowledgeBase::readFile(const std::string& path) {
    std::ifstream in(path, std::ios::in | std::ios::binary);
    if (!in.is_open()) {
        return std::string();
    }
    std::ostringstream oss;
    oss << in.rdbuf();
    return oss.str();
}

std::vector<std::string> KnowledgeBase::splitSentences(const std::string& text) {
    std::vector<std::string> sentences;
    std::string current;
    current.reserve(text.size());

    auto flush = [&]() {
        const std::string cleaned = trim(current);
        current.clear();
        if (!cleaned.empty()) {
            sentences.push_back(cleaned);
        }
    };

    const std::size_t n = text.size();
    std::size_t i = 0;
    while (i < n) {
        const unsigned char b0 = static_cast<unsigned char>(text[i]);
        if (b0 == '\n' || b0 == '\r' || b0 == '.' || b0 == '!' || b0 == '?' || b0 == ';') {
            flush();
            if (b0 == '\r' && i + 1 < n && text[i + 1] == '\n') {
                ++i;
            }
            ++i;
            continue;
        }
        if (i + 2 < n) {
            const unsigned char b1 = static_cast<unsigned char>(text[i + 1]);
            const unsigned char b2 = static_cast<unsigned char>(text[i + 2]);
            const bool cnStop =
                (b0 == 0xE3 && b1 == 0x80 && (b2 == 0x82 || b2 == 0x81)) ||
                (b0 == 0xEF && b1 == 0xBC && (b2 == 0x81 || b2 == 0x9F || b2 == 0x9B));
            if (cnStop) {
                flush();
                i += 3;
                continue;
            }
        }
        current.push_back(static_cast<char>(b0));
        ++i;
    }
    flush();
    return sentences;
}

std::string KnowledgeBase::trim(const std::string& text) {
    const std::string space = " \t\n\r";
    const std::size_t start = text.find_first_not_of(space);
    if (start == std::string::npos) {
        return std::string();
    }
    const std::size_t end = text.find_last_not_of(space);
    return text.substr(start, end - start + 1);
}

bool KnowledgeBase::isMeaningfulToken(const std::string& token) {
    if (token.empty()) {
        return false;
    }
    if (stopTokens().count(token) != 0) {
        return false;
    }
    bool allSymbol = true;
    for (unsigned char byte : token) {
        if (!isAsciiPunctuationOrSpace(byte)) {
            allSymbol = false;
            break;
        }
    }
    if (allSymbol) {
        return false;
    }
    return containsAlnumOrCjk(token);
}

bool KnowledgeBase::isBigramToken(const std::string& token) {
    return Tokenizer::splitUtf8Chars(token).size() == 2;
}

int KnowledgeBase::tokenWeight(const std::string& token) {
    return isBigramToken(token) ? 3 : 1;
}

std::vector<std::string> KnowledgeBase::extractIndexTokens(const std::string& text) const {
    const Tokenizer::Result result = tokenizer_.tokenize(text);
    std::vector<std::string> tokens;
    tokens.reserve(result.allTokens.size());
    for (const std::string& token : result.allTokens) {
        if (isMeaningfulToken(token)) {
            tokens.push_back(token);
        }
    }
    return tokens;
}

void KnowledgeBase::indexSentence(const std::string& sentence, const std::string& source) {
    const std::vector<std::string> tokens = extractIndexTokens(sentence);
    if (tokens.empty()) {
        return;
    }

    SentenceRecord record;
    record.text = sentence;
    record.source = source;
    record.layer = pendingLayer_;
    record.layerLabel = pendingLabel_;
    record.weightNum = pendingWeightNum_;
    record.weightDen = pendingWeightDen_;
    record.embedding = edai::TextSimilarity::embed(sentence);
    for (const std::string& token : tokens) {
        record.termFreq[token] += 1;
    }

    const int sentenceId = static_cast<int>(sentences_.size());
    sentences_.push_back(record);
    cachedQuery_.clear();
    cachedHits_.clear();
    cachedTopK_ = 0;
    lastSearchUsedCache_ = false;
    for (const auto& entry : record.termFreq) {
        std::vector<int>& posting = invertedIndex_[entry.first];
        if (posting.empty() || posting.back() != sentenceId) {
            posting.push_back(sentenceId);
        }
    }
}

bool KnowledgeBase::loadFromFolderWithLayer(const std::string& folderPath, Layer layer,
                                            const std::string& layerLabel, int weightNum,
                                            int weightDen) {
    std::error_code ec;
    if (!fs::exists(folderPath, ec) || !fs::is_directory(folderPath, ec)) {
        return false;
    }

    const Layer savedLayer = pendingLayer_;
    const std::string savedLabel = pendingLabel_;
    const int savedNum = pendingWeightNum_;
    const int savedDen = pendingWeightDen_;
    pendingLayer_ = layer;
    pendingLabel_ = layerLabel;
    pendingWeightNum_ = weightNum;
    pendingWeightDen_ = weightDen;
    if (layer == Layer::Persona) {
        personaLayerLabel_ = layerLabel;
    }

    bool loadedAny = false;
    for (fs::recursive_directory_iterator it(folderPath, ec), end;
         it != end && !ec; it.increment(ec)) {
        if (ec) {
            break;
        }
        if (!it->is_regular_file(ec)) {
            continue;
        }
        if (loadDocumentWithLayer(it->path().string(), layer, layerLabel, weightNum,
                                  weightDen)) {
            loadedAny = true;
        }
    }

    pendingLayer_ = savedLayer;
    pendingLabel_ = savedLabel;
    pendingWeightNum_ = savedNum;
    pendingWeightDen_ = savedDen;
    return loadedAny;
}

bool KnowledgeBase::loadDocumentWithLayer(const std::string& filepath, Layer layer,
                                          const std::string& layerLabel, int weightNum,
                                          int weightDen) {
    if (!isSupportedFile(filepath)) {
        return false;
    }
    if (loadedFiles_.count(filepath) != 0) {
        return true;
    }

    const std::string content = readFile(filepath);
    if (content.empty()) {
        return false;
    }

    const std::vector<std::string> sentences = splitSentences(content);
    if (sentences.empty()) {
        return false;
    }

    const Layer savedLayer = pendingLayer_;
    const std::string savedLabel = pendingLabel_;
    const int savedNum = pendingWeightNum_;
    const int savedDen = pendingWeightDen_;
    pendingLayer_ = layer;
    pendingLabel_ = layerLabel;
    pendingWeightNum_ = weightNum;
    pendingWeightDen_ = weightDen;

    loadedFiles_.insert(filepath);
    for (const std::string& sentence : sentences) {
        indexSentence(sentence, filepath);
    }

    pendingLayer_ = savedLayer;
    pendingLabel_ = savedLabel;
    pendingWeightNum_ = savedNum;
    pendingWeightDen_ = savedDen;
    return true;
}

void KnowledgeBase::rebuildIndex() {
    invertedIndex_.clear();
    cachedQuery_.clear();
    cachedHits_.clear();
    cachedTopK_ = 0;
    lastSearchUsedCache_ = false;
    for (std::size_t i = 0; i < sentences_.size(); ++i) {
        const int sentenceId = static_cast<int>(i);
        for (std::unordered_map<std::string, int>::const_iterator it =
                 sentences_[i].termFreq.begin();
             it != sentences_[i].termFreq.end(); ++it) {
            std::vector<int>& posting = invertedIndex_[it->first];
            if (posting.empty() || posting.back() != sentenceId) {
                posting.push_back(sentenceId);
            }
        }
    }
}

int KnowledgeBase::scaledScore(int raw, int weightNum, int weightDen) const {
    if (weightDen <= 0) {
        return raw;
    }
    return (raw * weightNum) / weightDen;
}
