#include "KnowledgeBase.h"
#include "MemoryBank.h"
#include "TextSimilarity.h"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace {

int g_failed = 0;

void expectTrue(const char* name, bool ok) {
    if (ok) {
        std::cout << "[PASS] " << name << "\n";
    } else {
        std::cout << "[FAIL] " << name << "\n";
        ++g_failed;
    }
}

bool contains(const std::string& haystack, const std::string& needle) {
    return haystack.find(needle) != std::string::npos;
}

void writeFile(const std::string& path, const std::string& text) {
    std::ofstream out(path.c_str(), std::ios::trunc);
    out << text;
}

const KnowledgeBase::Hit* findHit(const std::vector<KnowledgeBase::Hit>& hits,
                                  const std::string& needle) {
    for (const KnowledgeBase::Hit& hit : hits) {
        if (contains(hit.sentence, needle)) {
            return &hit;
        }
    }
    return nullptr;
}

const MemoryBank::Hit* findMemoryHit(const std::vector<MemoryBank::Hit>& hits,
                                     const std::string& needle) {
    for (const MemoryBank::Hit& hit : hits) {
        if (contains(hit.text, needle)) {
            return &hit;
        }
    }
    return nullptr;
}

bool layerHas(const MemoryBank& bank, MemoryBank::Layer layer,
              const std::string& needle) {
    const std::size_t size =
        layer == MemoryBank::Layer::Hot
            ? bank.hotSize()
            : (layer == MemoryBank::Layer::Warm ? bank.warmSize() : bank.coldSize());
    for (std::size_t i = 0; i < size; ++i) {
        const std::string text =
            layer == MemoryBank::Layer::Hot
                ? bank.hotText(i)
                : (layer == MemoryBank::Layer::Warm ? bank.warmText(i) : bank.coldText(i));
        if (contains(text, needle)) {
            return true;
        }
    }
    return false;
}

}  // namespace

int main() {
    const std::string dir = "testdata/stage42";
    std::filesystem::create_directories(dir + "/kb");
    std::filesystem::create_directories(dir + "/memory");
    std::filesystem::create_directories(dir + "/forget");
    std::filesystem::create_directories(dir + "/fade");

    std::cout << "===== 1. Deterministic hybrid text similarity =====\n";
    {
        const std::vector<float> sword = edai::TextSimilarity::embed("碎星剑");
        const std::vector<float> swordAgain = edai::TextSimilarity::embed("碎星剑");
        expectTrue("embedding_stable", sword == swordAgain);
        expectTrue("embedding_self_similar",
                   edai::TextSimilarity::cosine(sword, sword) > 0.99);
        const double crossLingual = edai::TextSimilarity::cosine(
            edai::TextSimilarity::embed("fire"),
            edai::TextSimilarity::embed("火"));
        std::cout << "cross-lingual fire/火=" << crossLingual << "\n";
        expectTrue("concept_alias_bridges_languages", crossLingual > 0.5);
        const edai::HybridTextScore combined =
            edai::TextSimilarity::combine(4, 4, 0.8);
        expectTrue("hybrid_combines_signals",
                   combined.keyword == 1.0 && combined.semantic == 0.8 &&
                       combined.hybrid > 0.8 &&
                       contains(combined.reason, "keyword+vector"));
        const edai::HybridTextScore rejected =
            edai::TextSimilarity::combine(0, 4, 0.05);
        expectTrue("hybrid_rejects_weak_vector", rejected.hybrid == 0.0);
    }

    std::cout << "===== 2. KnowledgeBase hybrid retrieval =====\n";
    {
        writeFile(dir + "/kb/world.txt",
                  "今天天气很好。\n"
                  "火元素生物怕水，这是它们的弱点。\n"
                  "铁匠会打造火属性武器。\n");
        KnowledgeBase kb;
        expectTrue("kb_load", kb.loadFromFolder(dir + "/kb"));

        const std::vector<KnowledgeBase::Hit> exact = kb.search("今天天气", 3);
        expectTrue("exact_hit_present",
                   findHit(exact, "今天天气很好") != nullptr);
        expectTrue("exact_hit_is_top",
                   !exact.empty() && contains(exact.front().sentence, "今天天气很好"));
        expectTrue("exact_hit_has_keyword_signal",
                   !exact.empty() && exact.front().keywordScore > 0.0 &&
                       exact.front().hybridScore > 0.0);

        const std::vector<KnowledgeBase::Hit> semantic =
            kb.search("fire monster weakness", 3);
        const KnowledgeBase::Hit* semanticHit = findHit(semantic, "火元素");
        std::cout << "semantic hits=" << semantic.size() << "\n";
        expectTrue("semantic_only_hit_present", semanticHit != nullptr);
        if (semanticHit != nullptr) {
            expectTrue("semantic_only_has_no_keyword",
                       semanticHit->score == 0 && semanticHit->keywordScore == 0.0);
            expectTrue("semantic_only_has_vector_signal",
                       semanticHit->semanticScore >=
                               edai::TextSimilarity::kSemanticCandidateThreshold &&
                           semanticHit->hybridScore > 0.0);
            expectTrue("semantic_reason_is_explainable",
                       contains(semanticHit->matchReason, "vector"));
        }

        const std::vector<KnowledgeBase::Hit> hybrid = kb.search("火怪弱点", 3);
        const KnowledgeBase::Hit* hybridHit = findHit(hybrid, "火元素");
        expectTrue("hybrid_hit_present", hybridHit != nullptr);
        if (hybridHit != nullptr) {
            expectTrue("hybrid_has_both_signals",
                       hybridHit->keywordScore > 0.0 &&
                           hybridHit->semanticScore > 0.0 &&
                           contains(hybridHit->matchReason, "keyword+vector"));
        }
    }

    std::cout << "===== 3. MemoryBank semantic recall =====\n";
    {
        MemoryBank bank("hybrid", dir + "/memory");
        bank.clear();
        expectTrue("memory_append",
                   bank.appendMemory("user", "铁匠会打造火属性武器", "平静"));
        const std::vector<MemoryBank::Hit> hits = bank.search("fire weapon", 3);
        const MemoryBank::Hit* hit = findMemoryHit(hits, "火属性武器");
        std::cout << "memory semantic hits=" << hits.size() << "\n";
        expectTrue("memory_semantic_hit_present", hit != nullptr);
        if (hit != nullptr) {
            expectTrue("memory_semantic_has_vector_signal",
                       hit->semanticScore >=
                               edai::TextSimilarity::kSemanticCandidateThreshold &&
                           hit->hybridScore > 0.0);
            expectTrue("memory_semantic_reason",
                       contains(hit->matchReason, "vector"));
        }
    }

    std::cout << "===== 4. Importance-aware forgetting =====\n";
    {
        MemoryBank bank("forget", dir + "/forget");
        bank.clear();
        MemoryBank::ForgettingPolicy policy;
        policy.coldCapacity = 3;
        policy.lowImportanceThreshold = 0.10;
        bank.setForgettingPolicy(policy);
        expectTrue("policy_applied",
                   bank.forgettingPolicy().coldCapacity == 3 &&
                       std::fabs(bank.forgettingPolicy().lowImportanceThreshold - 0.10) <
                           1e-9);

        MemoryBank::MemoryEvent high;
        high.text = "高重要度：答应守夜";
        high.speakerId = "player";
        high.eventType = "promise";
        high.importance = 0.95;
        expectTrue("high_event_added", bank.appendEvent(high));

        MemoryBank::MemoryEvent low;
        low.text = "低重要度：普通闲聊";
        low.speakerId = "player";
        low.importance = 0.02;
        expectTrue("low_event_added", bank.appendEvent(low));

        for (int i = 1; i <= 60; ++i) {
            std::ostringstream oss;
            oss << "第" << i << "轮闲聊";
            bank.appendMemory("user", oss.str(), "平静");
        }
        std::cout << "forget layers hot=" << bank.hotSize()
                  << " warm=" << bank.warmSize()
                  << " cold=" << bank.coldSize()
                  << " forgotten=" << bank.forgottenCount() << "\n";
        expectTrue("cold_capacity_enforced", bank.coldSize() == 3);
        expectTrue("low_value_memories_forgotten", bank.forgottenCount() > 0);
        expectTrue("high_value_memory_retained",
                   layerHas(bank, MemoryBank::Layer::Cold, "高重要度"));
        expectTrue("low_value_memory_dropped",
                   !layerHas(bank, MemoryBank::Layer::Cold, "低重要度"));
        double bestRetention = 0.0;
        for (std::size_t i = 0; i < bank.coldSize(); ++i) {
            bestRetention = std::max(bestRetention, bank.coldRetentionScore(i));
        }
        expectTrue("retention_score_prefers_important",
                   bestRetention > 0.7 && bank.coldImportance(0) > 0.9);
    }

    std::cout << "===== 5. Low-importance details fade directly to cold =====\n";
    {
        MemoryBank bank("fade", dir + "/fade");
        bank.clear();
        MemoryBank::ForgettingPolicy policy;
        policy.coldCapacity = 10;
        policy.lowImportanceThreshold = 0.10;
        bank.setForgettingPolicy(policy);
        MemoryBank::MemoryEvent low;
        low.text = "低重要度：普通闲聊";
        low.speakerId = "player";
        low.importance = 0.02;
        expectTrue("fade_event_added", bank.appendEvent(low));
        for (int i = 1; i <= 12; ++i) {
            std::ostringstream oss;
            oss << "第" << i << "轮闲聊";
            bank.appendMemory("user", oss.str(), "平静");
        }
        std::cout << "fade cold=" << bank.coldSize() << "\n"
                  << bank.formatLayerDump(MemoryBank::Layer::Cold) << "\n";
        expectTrue("low_value_reaches_cold", bank.coldSize() > 0);
        expectTrue("low_value_cold_is_marked_low",
                   bank.coldSize() > 0 && bank.coldImportance(0) < 0.05);
    }

    if (g_failed != 0) {
        std::cout << "stage42 roadmap P2: FAIL count=" << g_failed << "\n";
        return 1;
    }
    std::cout << "stage42 roadmap P2: PASS\n";
    return 0;
}
