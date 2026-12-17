#include "LlmConfig.h"
#include "MemorySummarizer.h"
#include "MockLlmEngine.h"
#include "QueryRewriter.h"

#include <cstdlib>
#include <iostream>
#include <sstream>
#include <string>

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

std::string captureRewrite(QueryRewriter* rewriter, const std::string& input,
                           std::string* err) {
    std::ostringstream captured;
    std::streambuf* old = std::cerr.rdbuf(captured.rdbuf());
    const std::string out = rewriter->rewrite(input);
    std::cerr.rdbuf(old);
    if (err != nullptr) {
        *err = captured.str();
    }
    return out;
}

std::string captureWarm(MemorySummarizer* summarizer, const std::string& input,
                        std::string* err) {
    std::ostringstream captured;
    std::streambuf* old = std::cerr.rdbuf(captured.rdbuf());
    const std::string out = summarizer->summarizeWarm(input);
    std::cerr.rdbuf(old);
    if (err != nullptr) {
        *err = captured.str();
    }
    return out;
}

}

int main() {
    std::cout << "===== LlmConfig routerModelPath =====\n";
    LlmConfig defaults = LlmConfig::fromEnvOrDefaults();
    expectTrue("default_router_empty", defaults.routerModelPath.empty());

    ::setenv("EDAI_ROUTER_MODEL_PATH", "models/Qwen2.5-0.5B-Instruct.gguf", 1);
    const LlmConfig fromEnv = LlmConfig::fromEnvOrDefaults();
    expectTrue("env_router_path",
               fromEnv.routerModelPath == "models/Qwen2.5-0.5B-Instruct.gguf");
    ::unsetenv("EDAI_ROUTER_MODEL_PATH");

    std::cout << "===== QueryRewriter pollution =====\n";
    expectTrue("pollute_empty", QueryRewriter::isPolluted(""));
    expectTrue("pollute_punct_comma", QueryRewriter::isPolluted("苹果，村子"));
    expectTrue("pollute_punct_period", QueryRewriter::isPolluted("村里果园。"));
    expectTrue("pollute_punct_question", QueryRewriter::isPolluted("天气怎么样？"));
    expectTrue("pollute_please", QueryRewriter::isPolluted("请输出关键词"));
    expectTrue("pollute_rewrite_word", QueryRewriter::isPolluted("以下问题改写结果"));
    expectTrue("pollute_oversize",
               QueryRewriter::isPolluted(
                   "这是一句超过三十个汉字用来触发查询重写污染判定的超长输出内容啊"));
    expectTrue("clean_keywords",
               !QueryRewriter::isPolluted("魔法学院 位置 路线"));
    expectTrue("parse_rejects_polluted",
               QueryRewriter::parseKeywords("请把以下问题改写成 3-5 个关键词").empty());

    MockLlmEngine rewriteMock;
    rewriteMock.setStreamDelay(std::chrono::milliseconds(0));
    QueryRewriter rewriter(&rewriteMock);

    rewriteMock.enqueueReply("请把以下问题改写成 3-5 个关键词");
    std::string err;
    const std::string polluted = captureRewrite(&rewriter, "摩法学院在哪", &err);
    std::cout << "polluted rewrite err=[" << err << "]\n";
    expectTrue("rewrite_polluted_empty", polluted.empty());
    expectTrue("rewrite_polluted_log",
               contains(err, "[警告] 查询重写输出被污染，已回退直接检索"));

    rewriteMock.enqueueReply("魔法学院 位置 路线");
    const std::string clean = rewriter.rewrite("摩法学院在哪");
    expectTrue("rewrite_clean_ok", clean == "魔法学院 位置 路线");

    std::cout << "===== MemorySummarizer pollution =====\n";
    expectTrue("sum_pollute_empty", MemorySummarizer::isPolluted("", 30));
    expectTrue("sum_pollute_please", MemorySummarizer::isPolluted("请压缩这段", 30));
    expectTrue("sum_pollute_memory", MemorySummarizer::isPolluted("这段记忆很长", 30));
    expectTrue("sum_pollute_oversize",
               MemorySummarizer::isPolluted(
                   "玩家说碎星剑还放在村口仓库镇长答应今晚亲自去看一眼顺便问收成了", 30));
    expectTrue("sum_clean", !MemorySummarizer::isPolluted("镇长去看果园", 30));

    MockLlmEngine sumMock;
    sumMock.setStreamDelay(std::chrono::milliseconds(0));
    MemorySummarizer summarizer(&sumMock);
    sumMock.enqueueReply("请把以下记忆压缩成一句摘要");
    const std::string badWarm = captureWarm(&summarizer, "玩家去了果园", &err);
    std::cout << "sum polluted err=[" << err << "]\n";
    expectTrue("warm_polluted_empty", badWarm.empty());
    expectTrue("warm_polluted_log",
               contains(err, "[警告] 摘要输出被污染，已回退规则截断"));

    sumMock.enqueueReply("镇长去看果园");
    const std::string goodWarm = summarizer.summarizeWarm("玩家去了果园");
    expectTrue("warm_clean_ok", goodWarm == "镇长去看果园");

    std::cout << "===== setEngine injection =====\n";
    MockLlmEngine mainEngine;
    MockLlmEngine routerEngine;
    mainEngine.setStreamDelay(std::chrono::milliseconds(0));
    routerEngine.setStreamDelay(std::chrono::milliseconds(0));
    QueryRewriter injected(&mainEngine);
    injected.setEngine(&routerEngine);
    expectTrue("rewriter_engine_switched", injected.engine() == &routerEngine);
    routerEngine.enqueueReply("火元素 生物 弱点");
    mainEngine.enqueueReply("不该走主引擎");
    const std::string routed = injected.rewrite("火怪怕什么");
    expectTrue("rewrite_uses_router", routed == "火元素 生物 弱点");
    expectTrue("router_called", routerEngine.generateCount() >= 1);
    expectTrue("main_not_called", mainEngine.generateCount() == 0);

    MemorySummarizer injectedSum(&mainEngine);
    injectedSum.setEngine(&routerEngine);
    expectTrue("summarizer_engine_switched", injectedSum.engine() == &routerEngine);

    if (g_failed != 0) {
        std::cout << "17.5 router engine: FAIL count=" << g_failed << "\n";
        return 1;
    }
    std::cout << "17.5 router engine: PASS\n";
    return 0;
}
