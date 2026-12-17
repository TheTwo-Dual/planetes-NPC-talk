#include "UserProfile.h"

#include <fstream>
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
    const std::string path = "testdata/stage6_user_profile.txt";
    {
        std::ofstream seed(path.c_str(), std::ios::trunc);
        seed << "name=\ninteractions=0\n";
    }

    UserProfile profile(path);
    expectTrue("load_existing", profile.load());
    expectTrue("default_name_empty", profile.displayName().empty());
    expectTrue("resolved_fallback", profile.resolvedName() == "旅人");
    expectTrue("count_zero", profile.interactionCount() == 0);

    const std::string anonSnippet = profile.systemPromptSnippet();
    std::cout << "anon snippet=[" << anonSnippet << "]\n";
    expectTrue("anon_snippet",
               anonSnippet == "你正在和当前对话对象旅人交流，这是第0次。");

    profile.setDisplayName("  小明  ");
    expectTrue("name_trimmed", profile.displayName() == "小明");
    profile.recordInteraction();
    profile.recordInteraction();
    profile.recordInteraction();
    expectTrue("count_three", profile.interactionCount() == 3);
    expectTrue("save_ok", profile.save());

    const std::string namedSnippet = profile.systemPromptSnippet();
    std::cout << "named snippet=[" << namedSnippet << "]\n";
    expectTrue("named_snippet",
               namedSnippet == "你正在和当前对话对象小明交流，这是第3次。");

    UserProfile reloaded(path);
    expectTrue("reload", reloaded.load());
    expectTrue("reload_name", reloaded.displayName() == "小明");
    expectTrue("reload_count", reloaded.interactionCount() == 3);
    std::cout << "reloaded snippet=[" << reloaded.systemPromptSnippet() << "]\n";
    expectTrue("reload_snippet",
               reloaded.systemPromptSnippet() == namedSnippet);

    UserProfile missing("testdata/stage6_missing_profile.txt");
    expectTrue("missing_file_load_false", !missing.load());
    expectTrue("missing_keeps_defaults",
               missing.displayName().empty() && missing.interactionCount() == 0);

    if (g_failed != 0) {
        std::cout << "stage6 UserProfile: FAIL count=" << g_failed << "\n";
        return 1;
    }
    std::cout << "stage6 UserProfile: PASS\n";
    return 0;
}
