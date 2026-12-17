#include "DebugCommands.h"
#include "KnowledgeBase.h"
#include "MockLlmEngine.h"
#include "Persona.h"
#include "PromptBuilder.h"
#include "ResponseGenerator.h"

#include <chrono>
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

std::vector<KnowledgeBase::Hit> sampleHits() {
    std::vector<KnowledgeBase::Hit> hits;
    KnowledgeBase::Hit a;
    a.sentence = "村里今年麦子长势不错";
    a.source = "farm.txt";
    a.score = 4;
    a.layerLabel = "农民常识";
    hits.push_back(a);
    return hits;
}

}

int main() {
    std::filesystem::create_directories("testdata/personas");
    writeFile("testdata/personas/farmer19.txt",
              "name=农民老汉\n"
              "age=45\n"
              "occupation=农民\n"
              "personality=说话朴实，只关心地里的庄稼和天气\n"
              "intellect=目不识丁\n"
              "knowledgeScope=只懂农活和天气\n"
              "attitude=谦逊友善\n"
              "talkWillingness=100\n"
              "knowledge=data\n"
              "knowledge_dir=testdata/knowledge/personas/farmer\n");

    Persona farmer;
    expectTrue("load_farmer", farmer.loadPersona("testdata/personas/farmer19.txt"));

    PromptBuilder builder;
    builder.setPersona(&farmer);
    FeatureFlags flags;
    flags.enableFunctionCall = false;
    flags.enableCache = false;
    flags.enableSecurity = false;
    builder.setFlags(flags);

    MockLlmEngine mock;
    mock.setStreamDelay(std::chrono::milliseconds(0));
    ResponseGenerator generator(7, &mock, builder);
    generator.setFlags(flags);
    generator.setPersona(&farmer);
    const std::vector<KnowledgeBase::Hit> hits = sampleHits();

    farmer.setTalkWillingness(80);
    const std::string prompt80 = builder.buildChatMl("地里麦子怎么样", hits);
    std::cout << "===== prompt w=80 =====\n" << prompt80 << "===== end =====\n";
    expectTrue("w80_no_end_hint",
               !contains(prompt80, "主动找理由结束对话") &&
                   !contains(prompt80, "直接用一两句话收尾"));
    expectTrue("w80_mood_ok", contains(prompt80, "你心情不错"));
    expectTrue("w80_autoEndHint_empty", farmer.autoEndHint().empty());
    expectTrue("w80_still_talks", !farmer.refusesTalk());

    farmer.setTalkWillingness(40);
    const std::string prompt40 = builder.buildChatMl("还能再聊会儿吗", hits);
    std::cout << "===== prompt w=40 =====\n" << prompt40 << "===== end =====\n";
    expectTrue("w40_end_hint", contains(prompt40, "主动找理由结束对话"));
    expectTrue("w40_no_hard_end", !contains(prompt40, "直接用一两句话收尾"));
    expectTrue("w40_autoEndHint", contains(farmer.autoEndHint(), "主动找理由结束对话"));
    expectTrue("w40_still_talks", !farmer.refusesTalk());

    farmer.setTalkWillingness(15);
    const std::string prompt15 = builder.buildChatMl("再聊一句", hits);
    std::cout << "===== prompt w=15 =====\n" << prompt15 << "===== end =====\n";
    expectTrue("w15_short_end_hint", contains(prompt15, "直接用一两句话收尾"));
    expectTrue("w15_no_soft_end", !contains(prompt15, "主动找理由结束对话"));
    expectTrue("w15_autoEndHint", contains(farmer.autoEndHint(), "直接用一两句话收尾"));
    expectTrue("w15_still_talks", !farmer.refusesTalk());

    farmer.setTalkWillingness(10);
    expectTrue("w10_still_talks", !farmer.refusesTalk());
    expectTrue("w10_short_end", contains(farmer.autoEndHint(), "直接用一两句话收尾"));

    farmer.setTalkWillingness(9);
    expectTrue("w9_refuses", farmer.refusesTalk());
    expectTrue("w9_no_hint", farmer.autoEndHint().empty());

    farmer.setTalkWillingness(5);
    expectTrue("w5_refuses", farmer.refusesTalk());
    const int callsBefore = mock.generateCount();
    const ResponseGenerator::GenerateResult refused =
        generator.generateWithContext("再聊一句", hits);
    std::cout << "refused=[" << refused.text << "]\n";
    expectTrue("w5_named_reply",
               refused.text == Persona::talkRefusedReply(farmer.name()));
    expectTrue("w5_named_contains", contains(refused.text, "农民老汉"));
    expectTrue("w5_mode", refused.mode == ResponseGenerator::GenerateMode::TalkRefused);
    expectTrue("w5_flag", refused.refusedTalk);
    expectTrue("w5_no_llm", mock.generateCount() == callsBefore);

    farmer.setTalkWillingness(0);
    expectTrue("w0_still_refuses", farmer.refusesTalk());

    farmer.setTalkWillingness(40);
    mock.enqueueReply("天色不早了，我该去干活，改天再聊。");
    std::ostringstream warn;
    generator.setWarningStream(&warn);
    const int callsBeforeEnd = mock.generateCount();
    const ResponseGenerator::GenerateResult ended =
        generator.generateWithContext("那就再聊会儿", hits);
    std::cout << "ended=[" << ended.text << "]\n";
    std::cout << "end warning=[" << warn.str() << "]";
    expectTrue("keyword_mode_llm", ended.mode == ResponseGenerator::GenerateMode::Llm);
    expectTrue("keyword_used_llm", mock.generateCount() == callsBeforeEnd + 1);
    expectTrue("keyword_sets_zero", farmer.talkWillingness() == 0);
    expectTrue("keyword_log", contains(warn.str(), "[对话结束] NPC 主动结束了对话"));
    expectTrue("keyword_then_refuses", farmer.refusesTalk());

    farmer.setTalkWillingness(80);
    mock.enqueueReply("改天有空再聊麦子。");
    const ResponseGenerator::GenerateResult highWill =
        generator.generateWithContext("麦子收成如何", hits);
    std::cout << "highWill=[" << highWill.text << "]\n";
    expectTrue("w80_keyword_keeps_will", farmer.talkWillingness() == 80);

    farmer.setTalkWillingness(40);
    mock.enqueueReply("地里麦子长得还行。");
    const ResponseGenerator::GenerateResult noEnd =
        generator.generateWithContext("麦子怎么样", hits);
    std::cout << "noEnd=[" << noEnd.text << "]\n";
    expectTrue("no_keyword_keeps_will", farmer.talkWillingness() == 40);

    std::string personaPath = "testdata/personas/farmer19.txt";
    bool personaLoaded = true;
    DebugContext ctx;
    ctx.persona = &farmer;
    ctx.personaPath = &personaPath;
    ctx.personaLoaded = &personaLoaded;
    ctx.personaDir = "testdata/personas";
    ctx.promptBuilder = &builder;
    DebugCommands debug(ctx);

    farmer.setTalkWillingness(12);
    const std::string resetOut = debug.execute("/state willingness reset");
    std::cout << "reset=[" << resetOut << "]\n";
    expectTrue("reset_message", contains(resetOut, "已设置对话意愿=100"));
    expectTrue("reset_value", farmer.talkWillingness() == 100);

    const std::string help = DebugCommands::helpText();
    expectTrue("help_has_reset", contains(help, "/state willingness reset"));

    if (g_failed != 0) {
        std::cout << "stage19 auto end: FAIL count=" << g_failed << "\n";
        return 1;
    }
    std::cout << "stage19 auto end: PASS\n";
    return 0;
}
