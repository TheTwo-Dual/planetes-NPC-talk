#include "KnowledgeBase.h"
#include "MemoryBank.h"
#include "MockLlmEngine.h"
#include "PromptBuilder.h"
#include "ResponseGenerator.h"

#include <chrono>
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

std::vector<KnowledgeBase::Hit> sampleHits() {
    std::vector<KnowledgeBase::Hit> hits;
    KnowledgeBase::Hit a;
    a.sentence = "村口铁匠铺还在营业";
    a.source = "village.txt";
    a.score = 8;
    hits.push_back(a);
    return hits;
}

std::vector<std::string> readLines(const std::string& path) {
    std::vector<std::string> lines;
    std::ifstream in(path.c_str());
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && !edai::schema::isHeader(line)) {
            lines.push_back(line);
        }
    }
    return lines;
}

int countPrefix(const std::vector<std::string>& lines, const std::string& prefix) {
    int n = 0;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (lines[i].compare(0, prefix.size(), prefix) == 0) {
            ++n;
        }
    }
    return n;
}

}

int main() {
    MemoryBank bank("mayor", "testdata");
    bank.clear();
    expectTrue("start_empty", bank.size() == 0);

    MockLlmEngine mock;
    mock.setStreamDelay(std::chrono::milliseconds(0));
    PromptBuilder builder;
    ResponseGenerator generator(7, &mock, builder);
    generator.setMemoryBank(&bank);
    const std::vector<KnowledgeBase::Hit> hits = sampleHits();

    const std::string users[3] = {"今天天气怎么样", "铁匠铺还开着吗", "村里有什么新闻"};
    for (int i = 0; i < 3; ++i) {
        expectTrue(("append_user_" + std::to_string(i)).c_str(),
                   bank.appendMemory("user", users[i]));
        const ResponseGenerator::GenerateResult reply =
            generator.generateWithContext(users[i], hits);
        std::cout << "round " << i << " user=[" << users[i] << "] ai=[" << reply.text
                  << "]\n";
        expectTrue(("append_assistant_" + std::to_string(i)).c_str(),
                   bank.appendMemory("assistant", reply.text));
    }

    std::cout << "bank size after 3 rounds=" << bank.size() << "\n";
    expectTrue("six_records_in_memory", bank.size() == 6);

    const std::vector<std::string> lines = readLines(bank.filePath());
    std::cout << "file path=[" << bank.filePath() << "] lines=" << lines.size() << "\n";
    for (std::size_t i = 0; i < lines.size(); ++i) {
        std::cout << "file[" << i << "]=[" << lines[i] << "]\n";
    }
    expectTrue("file_has_six_lines", lines.size() == 6);
    expectTrue("three_user_lines", countPrefix(lines, "player: ") == 3);
    expectTrue("three_assistant_lines", countPrefix(lines, "assistant: ") == 3);
    expectTrue("first_is_user", lines[0].find("player: 今天天气怎么样") != std::string::npos);
    expectTrue("second_is_assistant",
               lines[1].compare(0, 11, "assistant: ") == 0);
    expectTrue("file_name_keeps_role",
               bank.filePath().find("memory_bank_mayor.txt") != std::string::npos);

    MemoryBank reloaded("mayor", "testdata");
    expectTrue("reload_ok", reloaded.load());
    expectTrue("reload_six", reloaded.size() == 6);
    expectTrue("reload_first_user",
               reloaded.recordText(0).find("今天天气怎么样") != std::string::npos);

    const std::string oldest = reloaded.recordText(0);
    std::cout << "oldest before overflow=[" << oldest << "]\n";
    bool fillOk = true;
    const int need = static_cast<int>(MemoryBank::kMaxRecords - reloaded.size());
    for (int i = 0; i < need; ++i) {
        std::ostringstream oss;
        oss << "extra-" << i;
        if (!reloaded.appendMemory("user", oss.str())) {
            fillOk = false;
            break;
        }
    }
    expectTrue("fill_to_cap", fillOk);
    std::cout << "size at cap=" << reloaded.size() << "\n";
    expectTrue("at_100", reloaded.size() == MemoryBank::kMaxRecords);
    expectTrue("oldest_still_present_at_cap",
               reloaded.recordText(0).find("今天天气怎么样") != std::string::npos);

    expectTrue("overflow_append", reloaded.appendMemory("user", "overflow-new"));
    std::cout << "size after overflow=" << reloaded.size() << "\n";
    expectTrue("stays_100", reloaded.size() == MemoryBank::kMaxRecords);
    expectTrue("oldest_dropped", reloaded.recordText(0) != oldest);
    // 下一条是 assistant 回复；它可能复述旧内容，所以只检查旧 user 记录本身已不在首位。
    expectTrue("oldest_user_line_gone",
               reloaded.recordText(0).compare(0, 11, "assistant: ") == 0);
    expectTrue("newest_kept",
               reloaded.recordText(reloaded.size() - 1).find("overflow-new") !=
                   std::string::npos);

    const std::vector<std::string> capped = readLines(reloaded.filePath());
    std::cout << "capped file lines=" << capped.size()
              << " first=[" << (capped.empty() ? std::string() : capped.front())
              << "] last=[" << (capped.empty() ? std::string() : capped.back())
              << "]\n";
    expectTrue("file_also_100", capped.size() == MemoryBank::kMaxRecords);
    expectTrue("file_dropped_oldest",
               capped.empty() || capped.front() != oldest);
    expectTrue("file_has_newest",
               !capped.empty() &&
                   capped.back().find("overflow-new") != std::string::npos);

    if (g_failed != 0) {
        std::cout << "stage10 auto memory: FAIL count=" << g_failed << "\n";
        return 1;
    }
    std::cout << "stage10 auto memory: PASS\n";
    return 0;
}
