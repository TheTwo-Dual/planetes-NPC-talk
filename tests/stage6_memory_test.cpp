#include "DialogueMemory.h"

#include <iostream>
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

}

int main() {
    DialogueMemory memory(2);
    expectTrue("default_window_is_2_turns", memory.maxTurns() == 2);
    expectTrue("max_messages_is_4", memory.maxMessages() == 4);
    expectTrue("empty_at_start", memory.size() == 0);
    expectTrue("empty_format", memory.formatChatMl().empty());

    memory.addUser("第一轮用户");
    memory.addAssistant("第一轮助手");
    memory.addUser("第二轮用户");
    memory.addAssistant("第二轮助手");
    expectTrue("two_turns_keep_4", memory.size() == 4);

    memory.addUser("第三轮用户");
    memory.addAssistant("第三轮助手");
    std::cout << "after_3_turns size=" << memory.size() << "\n";
    expectTrue("third_turn_still_4", memory.size() == 4);

    const std::vector<ChatMessage> recent = memory.recent();
    expectTrue("oldest_dropped",
               recent.size() == 4 &&
                   recent[0].content == "第二轮用户" &&
                   recent[1].content == "第二轮助手" &&
                   recent[2].content == "第三轮用户" &&
                   recent[3].content == "第三轮助手");
    expectTrue("does_not_keep_first_turn",
               recent[0].content != "第一轮用户");

    const std::string chatMl = memory.formatChatMl();
    std::cout << "===== sliding window ChatML =====\n" << chatMl
              << "===== end window =====\n";
    expectTrue("format_has_user_tag", chatMl.find("<|im_start|>user") != std::string::npos);
    expectTrue("format_has_assistant_tag",
               chatMl.find("<|im_start|>assistant") != std::string::npos);
    expectTrue("format_omits_turn1",
               chatMl.find("第一轮用户") == std::string::npos);
    expectTrue("format_keeps_turn2",
               chatMl.find("第二轮用户") != std::string::npos);
    expectTrue("format_keeps_turn3",
               chatMl.find("第三轮助手") != std::string::npos);

    memory.addUser("");
    expectTrue("empty_content_ignored", memory.size() == 4);

    memory.clear();
    expectTrue("clear_empties", memory.size() == 0);

    DialogueMemory oneTurn(1);
    oneTurn.addUser("A");
    oneTurn.addAssistant("B");
    oneTurn.addUser("C");
    oneTurn.addAssistant("D");
    expectTrue("one_turn_window",
               oneTurn.size() == 2 &&
                   oneTurn.recent()[0].content == "C" &&
                   oneTurn.recent()[1].content == "D");

    if (g_failed != 0) {
        std::cout << "stage6 DialogueMemory: FAIL count=" << g_failed << "\n";
        return 1;
    }
    std::cout << "stage6 DialogueMemory: PASS\n";
    return 0;
}
