#include "DebugCommands.h"
#include "FeatureFlags.h"
#include "KnowledgeBase.h"
#include "MemoryBank.h"
#include "MockLlmEngine.h"
#include "PromptBuilder.h"
#include "ResponseGenerator.h"

#include <chrono>
#include <cstdlib>
#include <filesystem>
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

std::vector<KnowledgeBase::Hit> sampleHits() {
    std::vector<KnowledgeBase::Hit> hits;
    KnowledgeBase::Hit a;
    a.sentence = "铁匠铺的炉火整天烧着";
    a.source = "forge.txt";
    a.score = 8;
    hits.push_back(a);
    return hits;
}

}

int main() {
    std::filesystem::create_directories("testdata/stage22");

    const std::string raw =
        "（擦了擦汗）这炉火太旺了，你稍微等等。";
    const ResponseGenerator::EmoteParts parsed = ResponseGenerator::parseEmote(raw);
    std::cout << "parsed action=[" << parsed.action << "]\n";
    std::cout << "parsed dialogue=[" << parsed.dialogue << "]\n";
    std::cout << "parsed display=[" << parsed.display << "]\n";
    expectTrue("parse_action", parsed.action == "擦了擦汗");
    expectTrue("parse_dialogue", parsed.dialogue == "这炉火太旺了，你稍微等等。");
    expectTrue("parse_display_action", contains(parsed.display, "[动作] 擦了擦汗"));
    expectTrue("parse_display_dialogue",
               contains(parsed.display, "[对话] 这炉火太旺了，你稍微等等。"));

    const ResponseGenerator::EmoteParts ascii =
        ResponseGenerator::parseEmote("(点了点头)好，这就去。");
    expectTrue("parse_ascii_action", ascii.action == "点了点头");
    expectTrue("parse_ascii_dialogue", ascii.dialogue == "好，这就去。");

    PromptBuilder builder;
    FeatureFlags flags;
    flags.enableCache = false;
    flags.enableFunctionCall = false;
    flags.enableEmote = true;
    flags.enableJsonOutput = false;
    builder.setFlags(flags);
    const std::string prompt = builder.buildChatMl("炉火怎么样", sampleHits());
    std::cout << "===== emote prompt =====\n" << prompt << "===== end =====\n";
    expectTrue("prompt_has_emote_rule",
               contains(prompt, "你可以用括号 () 或 （） 来描写你的动作或神态"));
    expectTrue("prompt_has_five_char", contains(prompt, "5 字以内"));
    expectTrue("prompt_has_no_repeat",
               contains(prompt, "这一轮必须换一个动作"));

    MockLlmEngine mock;
    mock.setStreamDelay(std::chrono::milliseconds(0));
    mock.enqueueReply(raw);

    MemoryBank bank("stage22", "testdata/stage22");
    bank.clear();
    ResponseGenerator generator(7, &mock, builder);
    generator.setFlags(flags);
    generator.setMemoryBank(&bank);
    generator.setAutoMemoryWriteback(true);

    std::ostringstream console;
    console << "AI: ";
    const ResponseGenerator::GenerateResult reply =
        generator.generateWithContext("炉火怎么样", sampleHits());
    if (!reply.displayText.empty()) {
        console << reply.displayText;
    } else {
        console << reply.text;
    }
    console << "\n";
    const std::string printed = console.str();
    std::cout << "printed=[" << printed << "]\n";
    expectTrue("console_has_action", contains(printed, "[动作] 擦了擦汗"));
    expectTrue("console_has_dialogue",
               contains(printed, "[对话] 这炉火太旺了，你稍微等等。"));
    expectTrue("result_action", reply.emoteAction == "擦了擦汗");
    expectTrue("result_dialogue",
               reply.emoteDialogue == "这炉火太旺了，你稍微等等。");
    expectTrue("memory_one", bank.size() == 1);
    expectTrue("memory_dialogue_only",
               contains(bank.recordText(0), "这炉火太旺了，你稍微等等。"));
    expectTrue("memory_no_action",
               !contains(bank.recordText(0), "擦了擦汗"));
    expectTrue("memory_no_paren",
               !contains(bank.recordText(0), "（") &&
                   !contains(bank.recordText(0), "("));

    flags.enableEmote = false;
    builder.setFlags(flags);
    const std::string offPrompt = builder.buildChatMl("炉火怎么样", sampleHits());
    expectTrue("off_prompt_no_emote",
               !contains(offPrompt, "你可以用括号 () 或 （） 来描写你的动作或神态"));

    MemoryBank offBank("stage22_off", "testdata/stage22");
    offBank.clear();
    mock.enqueueReply(raw);
    ResponseGenerator offGen(8, &mock, builder);
    offGen.setFlags(flags);
    offGen.setMemoryBank(&offBank);
    offGen.setAutoMemoryWriteback(true);
    const ResponseGenerator::GenerateResult offReply =
        offGen.generateWithContext("炉火怎么样", sampleHits());
    std::cout << "off text=[" << offReply.text << "]\n";
    std::cout << "off display=[" << offReply.displayText << "]\n";
    expectTrue("off_keeps_raw", offReply.text == raw);
    expectTrue("off_display_raw", offReply.displayText == raw);
    expectTrue("off_no_split_action", offReply.emoteAction.empty());
    expectTrue("off_memory_raw",
               contains(offBank.recordText(0), "（擦了擦汗）"));

    FeatureFlags defaults;
    expectTrue("flag_default_on", defaults.enableEmote);
    ::setenv("EDAI_DISABLE_EMOTE", "1", 1);
    const FeatureFlags fromEnv = FeatureFlags::fromEnv();
    expectTrue("env_disables_emote", !fromEnv.enableEmote);
    ::unsetenv("EDAI_DISABLE_EMOTE");

    FeatureFlags live;
    live.enableEmote = true;
    DebugContext ctx;
    ctx.flags = &live;
    ctx.generator = &generator;
    DebugCommands debug(ctx);
    const std::string help = debug.execute("/help");
    expectTrue("help_has_emote_on", contains(help, "/emote on"));
    expectTrue("help_has_emote_off", contains(help, "/emote off"));
    const std::string turnedOff = debug.execute("/emote off");
    std::cout << "emote off=[" << turnedOff << "]\n";
    expectTrue("cmd_off", contains(turnedOff, "off"));
    expectTrue("flag_off", !live.enableEmote);
    expectTrue("generator_off", !generator.flags().enableEmote);
    const std::string turnedOn = debug.execute("/emote on");
    expectTrue("cmd_on", contains(turnedOn, "on"));
    expectTrue("flag_on", live.enableEmote);

    if (g_failed != 0) {
        std::cout << "stage22 emote: FAIL count=" << g_failed << "\n";
        return 1;
    }
    std::cout << "stage22 emote: PASS\n";
    return 0;
}
