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
    writeFile("testdata/personas/farmer.txt",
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
    expectTrue("load_farmer", farmer.loadPersona("testdata/personas/farmer.txt"));
    expectTrue("intellect", farmer.getIntellect() == "目不识丁");
    expectTrue("knowledge_scope", farmer.getKnowledgeScope() == "只懂农活和天气");
    expectTrue("attitude", farmer.getAttitude() == "谦逊友善");
    expectTrue("willingness_100", farmer.talkWillingness() == 100);

    PromptBuilder builder;
    builder.setPersona(&farmer);
    MockLlmEngine mock;
    mock.setStreamDelay(std::chrono::milliseconds(0));
    ResponseGenerator generator(7, &mock, builder);
    const std::vector<KnowledgeBase::Hit> hits = sampleHits();

    const std::string quantumQ = "请解释量子力学";
    const std::string prompt = builder.buildChatMl(quantumQ, hits);
    std::cout << "===== farmer quantum prompt =====\n" << prompt
              << "===== end =====\n";
    expectTrue("prompt_has_intellect",
               prompt.find("智力：目不识丁") != std::string::npos);
    expectTrue("prompt_has_scope",
               prompt.find("知识边界：只懂农活和天气") != std::string::npos);
    expectTrue("prompt_has_attitude",
               prompt.find("态度：谦逊友善") != std::string::npos);
    expectTrue("prompt_has_hard_rule",
               prompt.find("超出了你的 knowledgeScope") != std::string::npos);
    expectTrue("prompt_has_good_mood",
               prompt.find("你心情不错，愿意多聊几句") != std::string::npos);

    const ResponseGenerator::GenerateResult quantum =
        generator.generateWithContext(quantumQ, hits);
    std::cout << "quantum reply=[" << quantum.text << "]\n";
    std::cout << "quantum llm_calls=" << mock.generateCount() << "\n";
    expectTrue("quantum_mode_llm",
               quantum.mode == ResponseGenerator::GenerateMode::Llm);
    expectTrue("quantum_ignorant",
               quantum.text.find("俺大字不识几个") != std::string::npos);
    expectTrue("quantum_not_omniscient",
               quantum.text.find("量子") == std::string::npos);

    for (int i = 1; i <= 5; ++i) {
        const int before = farmer.talkWillingness();
        const std::string q = "地里麦子长得怎么样" + std::to_string(i);
        const std::string turnPrompt = builder.buildChatMl(q, hits);
        farmer.applyTalkTurn("");
        const int after = farmer.talkWillingness();
        std::cout << "turn " << i << " willingness " << before << " -> " << after
                  << " hint=[" << farmer.willingnessSnippet() << "]\n";
        expectTrue(("turn_decreased_" + std::to_string(i)).c_str(),
                   after == before - 5);
        expectTrue(("turn_prompt_value_" + std::to_string(i)).c_str(),
                   turnPrompt.find("对话意愿：" + std::to_string(before)) !=
                       std::string::npos);
        if (after >= 60) {
            expectTrue(("turn_mood_ok_" + std::to_string(i)).c_str(),
                       farmer.willingnessSnippet().find("心情不错") !=
                           std::string::npos);
        }
    }
    expectTrue("after_5_turns_75", farmer.talkWillingness() == 75);

    farmer.setTalkWillingness(25);
    const std::string impatientPrompt =
        builder.buildChatMl("还能再聊会儿吗", hits);
    std::cout << "===== impatient prompt =====\n" << impatientPrompt
              << "===== end =====\n";
    expectTrue("prompt_impatient",
               impatientPrompt.find("你已经很不耐烦") != std::string::npos);
    expectTrue("prompt_willingness_25",
               impatientPrompt.find("对话意愿：25") != std::string::npos);

    farmer.setTalkWillingness(0);
    expectTrue("refuses_at_0", farmer.refusesTalk());
    const int callsBeforeRefuse = mock.generateCount();
    const ResponseGenerator::GenerateResult refused =
        generator.generateWithContext("请解释量子力学", hits);
    std::cout << "refused=[" << refused.text << "]\n";
    std::cout << "mode_refused=" << static_cast<int>(refused.mode) << "\n";
    expectTrue("hard_block_text",
               refused.text == Persona::talkRefusedReply(farmer.name()));
    expectTrue("hard_block_mode",
               refused.mode == ResponseGenerator::GenerateMode::TalkRefused);
    expectTrue("hard_block_flag", refused.refusedTalk);
    expectTrue("hard_block_no_llm", mock.generateCount() == callsBeforeRefuse);

    farmer.setTalkWillingness(55);
    expectTrue("mid_tired",
               farmer.willingnessSnippet().find("你有点累了") != std::string::npos);

    farmer.setTalkWillingness(100);
    farmer.setCurrentState("战斗中");
    farmer.applyTalkTurn("");
    expectTrue("battle_minus_30", farmer.talkWillingness() == 70);
    farmer.applyTalkTurn("愤怒");
    expectTrue("battle_anger_minus_50", farmer.talkWillingness() == 20);

    farmer.setCurrentState("空闲");
    farmer.setTalkWillingness(40);
    farmer.applyTalkTurn("恐惧");
    expectTrue("fear_extra_20", farmer.talkWillingness() == 15);

    std::string personaPath = "testdata/personas/farmer.txt";
    bool personaLoaded = true;
    builder.setPersona(&farmer);
    DebugContext ctx;
    ctx.persona = &farmer;
    ctx.personaPath = &personaPath;
    ctx.personaLoaded = &personaLoaded;
    ctx.personaDir = "testdata/personas";
    ctx.promptBuilder = &builder;
    DebugCommands debug(ctx);

    const std::string shown = debug.execute("/state show");
    std::cout << "===== /state show =====\n" << shown << "===== end =====\n";
    expectTrue("show_intellect", shown.find("intellect=目不识丁") != std::string::npos);
    expectTrue("show_scope",
               shown.find("knowledgeScope=只懂农活和天气") != std::string::npos);
    expectTrue("show_attitude", shown.find("attitude=谦逊友善") != std::string::npos);

    const std::string willPrint = debug.execute("/state willingness");
    std::cout << "willingness print=[" << willPrint << "]\n";
    expectTrue("print_willingness",
               willPrint.find("对话意愿=") != std::string::npos);

    const std::string willSet = debug.execute("/state willingness set 88");
    std::cout << "willingness set=[" << willSet << "]\n";
    expectTrue("set_willingness_ok",
               willSet.find("已设置对话意愿=88") != std::string::npos);
    expectTrue("set_willingness_mem", farmer.talkWillingness() == 88);

    if (g_failed != 0) {
        std::cout << "stage14_15 self awareness: FAIL count=" << g_failed << "\n";
        return 1;
    }
    std::cout << "stage14_15 self awareness: PASS\n";
    return 0;
}
