#include "DebugCommands.h"
#include "FeatureFlags.h"
#include "KnowledgeBase.h"
#include "MockLlmEngine.h"
#include "QueryRewriter.h"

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

void writeFile(const std::string& path, const std::string& text) {
    std::ofstream out(path.c_str(), std::ios::trunc);
    out << text;
}

bool contains(const std::string& haystack, const std::string& needle) {
    return haystack.find(needle) != std::string::npos;
}

int topScore(const std::vector<KnowledgeBase::Hit>& hits) {
    if (hits.empty()) {
        return 0;
    }
    return hits.front().score;
}

}

int main() {
    std::filesystem::create_directories("testdata/kb_stage20");
    writeFile("testdata/kb_stage20/world.txt",
              "今天天气很好。明天可能下雨。\n"
              "村西有一座魔法高塔，负责看守路口。\n"
              "火元素生物怕水，这是它们的弱点。\n");

    KnowledgeBase kb;
    expectTrue("load_kb", kb.loadFromFolder("testdata/kb_stage20"));

    const std::vector<KnowledgeBase::Hit> typoDirect = kb.search("摩法学院在哪", 3);
    std::cout << "typo direct hits=" << typoDirect.size()
              << " top=" << topScore(typoDirect) << "\n";
    expectTrue("typo_direct_below_threshold",
               topScore(typoDirect) < QueryRewriter::kScoreThreshold);

    const std::vector<KnowledgeBase::Hit> weatherDirect = kb.search("今天天气", 3);
    std::cout << "weather direct hits=" << weatherDirect.size()
              << " top=" << topScore(weatherDirect) << "\n";
    expectTrue("weather_direct_hits", !weatherDirect.empty());
    expectTrue("weather_direct_high_score",
               topScore(weatherDirect) >= QueryRewriter::kScoreThreshold);
    expectTrue("weather_sentence",
               !weatherDirect.empty() &&
                   contains(weatherDirect.front().sentence, "今天天气很好"));

    MockLlmEngine mock;
    mock.setStreamDelay(std::chrono::milliseconds(0));
    QueryRewriter rewriter(&mock);

    const std::string rewritePrompt = QueryRewriter::buildPrompt("摩法学院在哪");
    expectTrue("prompt_has_instruction",
               contains(rewritePrompt, "请把以下问题改写成"));
    expectTrue("prompt_has_question", contains(rewritePrompt, "问题：摩法学院在哪"));
    expectTrue("parse_keywords",
               QueryRewriter::parseKeywords("魔法学院 位置 路线") ==
                   "魔法学院 位置 路线");
    expectTrue("parse_rejects_echo",
               QueryRewriter::parseKeywords("请把以下问题改写成 3-5 个关键词").empty());

    mock.enqueueReply("魔法学院 位置 路线");
    std::ostringstream typoLog;
    const int callsBeforeTypo = mock.generateCount();
    const QueryRewriter::SearchResult typo =
        rewriter.search(kb, "摩法学院在哪", 3, true, &typoLog);
    std::cout << "typo log=[" << typoLog.str() << "]";
    std::cout << "typo rewritten=[" << typo.rewrittenQuery << "] hits="
              << typo.hits.size() << " top=" << topScore(typo.hits) << "\n";
    if (!typo.hits.empty()) {
        std::cout << "typo hit=[" << typo.hits.front().displayText() << "]\n";
    }
    expectTrue("typo_rewritten", typo.rewritten);
    expectTrue("typo_keywords", typo.rewrittenQuery == "魔法学院 位置 路线");
    expectTrue("typo_used_llm", mock.generateCount() == callsBeforeTypo + 1);
    expectTrue("typo_log_trigger", contains(typoLog.str(), "[查询重写] 触发重写"));
    expectTrue("typo_hit_magic",
               !typo.hits.empty() && contains(typo.hits.front().sentence, "魔法"));
    expectTrue("typo_score_improved", topScore(typo.hits) > topScore(typoDirect));

    std::ostringstream weatherLog;
    const int callsBeforeWeather = mock.generateCount();
    const QueryRewriter::SearchResult weather =
        rewriter.search(kb, "今天天气", 3, true, &weatherLog);
    std::cout << "weather log=[" << weatherLog.str() << "]";
    expectTrue("weather_not_rewritten", !weather.rewritten);
    expectTrue("weather_no_extra_llm", mock.generateCount() == callsBeforeWeather);
    expectTrue("weather_skip_log", contains(weatherLog.str(), "精确命中"));
    expectTrue("weather_skip_no_trigger",
               !contains(weatherLog.str(), "触发重写"));
    expectTrue("weather_hit_kept",
               !weather.hits.empty() &&
                   contains(weather.hits.front().sentence, "今天天气很好"));

    mock.enqueueReply("魔法学院 位置 路线");
    std::ostringstream offLog;
    const int callsBeforeOff = mock.generateCount();
    const QueryRewriter::SearchResult off =
        rewriter.search(kb, "摩法学院在哪", 3, false, &offLog);
    std::cout << "off log=[" << offLog.str() << "]";
    expectTrue("flag_off_not_rewritten", !off.rewritten);
    expectTrue("flag_off_no_llm", mock.generateCount() == callsBeforeOff);
    expectTrue("flag_off_no_trigger_log", !contains(offLog.str(), "触发重写"));
    expectTrue("flag_off_same_as_direct", topScore(off.hits) == topScore(typoDirect));
    mock.clearQueuedReplies();

    FeatureFlags flags;
    expectTrue("flag_default_on", flags.enableQueryRewrite);
    flags.enableQueryRewrite = false;
    expectTrue("flag_can_disable", !flags.enableQueryRewrite);

    DebugContext ctx;
    ctx.engine = &mock;
    DebugCommands debug(ctx);
    const std::string rewritten = debug.execute("/query rewrite 摩法学院在哪");
    std::cout << "debug rewrite=[" << rewritten << "]\n";
    expectTrue("debug_rewrite_ok", contains(rewritten, "魔法学院 位置 路线"));
    expectTrue("debug_rewrite_label", contains(rewritten, "重写关键词"));

    const std::string help = DebugCommands::helpText();
    expectTrue("help_has_query_rewrite", contains(help, "/query rewrite <text>"));

    if (g_failed != 0) {
        std::cout << "stage20 query rewrite: FAIL count=" << g_failed << "\n";
        return 1;
    }
    std::cout << "stage20 query rewrite: PASS\n";
    return 0;
}
