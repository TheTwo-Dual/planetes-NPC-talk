#include "DebugCommands.h"
#include "MemorySummarizer.h"
#include "MockLlmEngine.h"
#include "QueryRewriter.h"
#include "Tokenizer.h"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <dirent.h>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <sys/stat.h>

#ifdef _WIN32
#include <direct.h>
#endif

namespace {

int makeDir(const std::string& path) {
#ifdef _WIN32
    return _mkdir(path.c_str());
#else
    return mkdir(path.c_str(), 0755);
#endif
}

}

DebugCommands::DebugCommands(const DebugContext& context) : ctx_(context) {}

bool DebugCommands::isCommand(const std::string& line) {
    const std::string cleaned = trim(line);
    return !cleaned.empty() && cleaned[0] == '/';
}

std::string DebugCommands::helpText() {
    return "调试指令:\n"
           "  /persona list\n"
           "  /persona <name>\n"
           "  /persona show <name>\n"
           "  /persona edit <name> <field> <value>\n"
           "  /persona create <name> <personality>\n"
           "  /persona delete <name>\n"
           "  /lore <keyword>\n"
           "  /lore list\n"
           "  /memory search <query>\n"
           "  /memory dump\n"
           "  /memory hot\n"
           "  /memory warm\n"
           "  /memory cold\n"
           "  /memory compress\n"
           "  /memory summary_test <text>\n"
           "  /memory clear\n"
           "  /state\n"
           "  /state show\n"
            "  /state willingness\n"
            "  /state willingness set <n>\n"
            "  /state willingness reset\n"
           "  /state set affection <n>\n"
           "  /state set status <value>\n"
           "  /game\n"
           "  /game set <key> <value>\n"
           "  /game clear\n"
            "  /cache clear\n"
             "  /query rewrite <text>\n"
             "  /emote on\n"
             "  /emote off\n"
             "  /json on\n"
             "  /json off\n"
             "  /context [json]\n"
             "  /help";
}

std::string DebugCommands::execute(const std::string& line) {
    const std::vector<std::string> tokens = tokenize(line);
    if (tokens.empty()) {
        return "空指令。输入 /help 查看列表。";
    }
    const std::string cmd = tokens[0];
    if (cmd == "/help") {
        return cmdHelp();
    }
    if (cmd == "/persona") {
        if (tokens.size() < 2) {
            return "用法: /persona list | /persona <name> | /persona show <name> | /persona edit <name> <field> <value> | /persona create <name> <personality> | /persona delete <name>";
        }
        if (tokens[1] == "list") {
            return cmdPersonaList();
        }
        if (tokens[1] == "show") {
            if (tokens.size() < 3) {
                return "用法: /persona show <name>";
            }
            return cmdPersonaShow(tokens[2]);
        }
        if (tokens[1] == "edit") {
            if (tokens.size() < 5) {
                return "用法: /persona edit <name> <field> <value>";
            }
            std::string value = tokens[4];
            for (std::size_t i = 5; i < tokens.size(); ++i) {
                value += " " + tokens[i];
            }
            return cmdPersonaEdit(tokens[2], tokens[3], value);
        }
        if (tokens[1] == "create") {
            if (tokens.size() < 4) {
                return "用法: /persona create <name> <personality>";
            }
            std::string personality = tokens[3];
            for (std::size_t i = 4; i < tokens.size(); ++i) {
                personality += " " + tokens[i];
            }
            return cmdPersonaCreate(tokens[2], personality);
        }
        if (tokens[1] == "delete") {
            if (tokens.size() < 3) {
                return "用法: /persona delete <name>";
            }
            return cmdPersonaDelete(tokens[2]);
        }
        return cmdPersonaSwitch(tokens[1]);
    }
    if (cmd == "/lore") {
        if (tokens.size() < 2) {
            return "用法: /lore list | /lore <keyword>";
        }
        if (tokens[1] == "list") {
            return cmdLoreList();
        }
        std::string keyword = tokens[1];
        for (std::size_t i = 2; i < tokens.size(); ++i) {
            keyword += " " + tokens[i];
        }
        return cmdLoreQuery(keyword);
    }
    if (cmd == "/memory") {
        if (tokens.size() < 2) {
            return "用法: /memory search <query> | /memory dump | /memory hot | /memory warm | /memory cold | /memory compress | /memory summary_test <text> | /memory clear";
        }
        if (tokens[1] == "dump") {
            return cmdMemoryDump();
        }
        if (tokens[1] == "clear") {
            return cmdMemoryClear();
        }
        if (tokens[1] == "hot") {
            return cmdMemoryLayer(MemoryBank::Layer::Hot);
        }
        if (tokens[1] == "warm") {
            return cmdMemoryLayer(MemoryBank::Layer::Warm);
        }
        if (tokens[1] == "cold") {
            return cmdMemoryLayer(MemoryBank::Layer::Cold);
        }
        if (tokens[1] == "compress") {
            return cmdMemoryCompress();
        }
        if (tokens[1] == "summary_test") {
            if (tokens.size() < 3) {
                return "用法: /memory summary_test <text>";
            }
            std::string text = tokens[2];
            for (std::size_t i = 3; i < tokens.size(); ++i) {
                text += " " + tokens[i];
            }
            return cmdMemorySummaryTest(text);
        }
        if (tokens[1] == "search") {
            if (tokens.size() < 3) {
                return "用法: /memory search <query>";
            }
            std::string query = tokens[2];
            for (std::size_t i = 3; i < tokens.size(); ++i) {
                query += " " + tokens[i];
            }
            return cmdMemorySearch(query);
        }
        return "未知记忆指令。输入 /help 查看列表。";
    }
    if (cmd == "/state") {
        if (tokens.size() == 1) {
            return cmdState();
        }
        if (tokens.size() >= 2 && tokens[1] == "show") {
            return cmdStateShow();
        }
        if (tokens.size() >= 2 &&
            (tokens[1] == "willingness" || tokens[1] == "talkWillingness")) {
            if (tokens.size() == 2) {
                return cmdStateWillingness();
            }
            if (tokens.size() >= 3 && tokens[2] == "reset") {
                return cmdStateResetWillingness();
            }
            if (tokens.size() >= 4 && tokens[2] == "set") {
                try {
                    return cmdStateSetWillingness(std::stoi(tokens[3]));
                } catch (...) {
                    return "对话意愿必须是整数。";
                }
            }
            return "用法: /state willingness | /state willingness set <n> | /state willingness reset";
        }
        if (tokens.size() >= 4 && tokens[1] == "set" && tokens[2] == "affection") {
            try {
                return cmdStateSetAffection(std::stoi(tokens[3]));
            } catch (...) {
                return "好感度必须是整数。";
            }
        }
        if (tokens.size() >= 4 && tokens[1] == "set" &&
            (tokens[2] == "status" || tokens[2] == "state")) {
            std::string value = tokens[3];
            for (std::size_t i = 4; i < tokens.size(); ++i) {
                value += " " + tokens[i];
            }
            return cmdStateSetStatus(value);
        }
        return "用法: /state | /state show | /state willingness | /state willingness set <n> | /state willingness reset | /state set affection <n> | /state set status <value>";
    }
    if (cmd == "/game") {
        if (tokens.size() == 1) {
            return cmdGame();
        }
        if (tokens[1] == "clear") {
            return cmdGameClear();
        }
        if (tokens[1] == "set") {
            if (tokens.size() < 4) {
                return "用法: /game set <key> <value>";
            }
            std::string value = tokens[3];
            for (std::size_t i = 4; i < tokens.size(); ++i) {
                value += " " + tokens[i];
            }
            return cmdGameSet(tokens[2], value);
        }
        return "用法: /game | /game set <key> <value> | /game clear";
    }
    if (cmd == "/cache") {
        if (tokens.size() >= 2 && tokens[1] == "clear") {
            return cmdCacheClear();
        }
        return "用法: /cache clear";
    }
    if (cmd == "/query") {
        if (tokens.size() >= 3 && tokens[1] == "rewrite") {
            std::string text = tokens[2];
            for (std::size_t i = 3; i < tokens.size(); ++i) {
                text += " " + tokens[i];
            }
            return cmdQueryRewrite(text);
        }
        return "用法: /query rewrite <text>";
    }
    if (cmd == "/context") {
        return cmdContext(tokens.size() >= 2 && tokens[1] == "json");
    }
    if (cmd == "/emote") {
        if (tokens.size() < 2) {
            return "用法: /emote on | /emote off";
        }
        return cmdEmote(tokens[1]);
    }
    if (cmd == "/json") {
        if (tokens.size() < 2) {
            return "用法: /json on | /json off";
        }
        return cmdJson(tokens[1]);
    }
    return "未知指令: " + cmd + "。输入 /help 查看列表。";
}

std::string DebugCommands::cmdHelp() const {
    return helpText();
}

std::string DebugCommands::cmdContext(bool json) const {
    const edai::ContextTrace* trace = nullptr;
    if (ctx_.generator != nullptr) {
        trace = &ctx_.generator->lastContextTrace();
    } else if (ctx_.promptBuilder != nullptr) {
        trace = &ctx_.promptBuilder->lastContextTrace();
    }
    if (trace == nullptr) {
        return "上下文追踪未就绪。";
    }
    if (trace->sections.empty()) {
        return "还没有构建过 Prompt。先发送一句话再查看 /context。";
    }
    return json ? edai::contextTraceToJson(*trace) : edai::formatContextTrace(*trace);
}

std::string DebugCommands::cmdPersonaList() const {
    const std::vector<std::string> files = listTxtFiles(ctx_.personaDir);
    if (files.empty()) {
        return "可用角色: （无）";
    }
    std::ostringstream oss;
    oss << "可用角色:";
    for (std::size_t i = 0; i < files.size(); ++i) {
        const std::string path = joinPath(ctx_.personaDir, files[i]);
        std::string display = fileStem(files[i]);
        std::string storedName;
        if (readPersonaName(path, &storedName) && !storedName.empty() &&
            storedName != display) {
            display += " (" + storedName + ")";
        }
        oss << "\n- " << display;
    }
    return oss.str();
}

std::string DebugCommands::cmdPersonaSwitch(const std::string& name) {
    if (ctx_.persona == nullptr || ctx_.personaPath == nullptr ||
        ctx_.personaLoaded == nullptr) {
        return "角色模块未就绪。";
    }
    const std::string path = resolvePersonaPath(name);
    if (path.empty()) {
        return "未找到角色: " + name;
    }
    if (*ctx_.personaLoaded) {
        const std::string oldRole =
            MemoryBank::roleFromPersona(ctx_.persona->name(), *ctx_.personaPath);
        ensureDirectory(ctx_.stateDir);
        ctx_.persona->saveState(joinPath(ctx_.stateDir, oldRole + ".state"));
    }
    if (!ctx_.persona->loadPersona(path)) {
        return "加载角色失败: " + path;
    }
    *ctx_.personaPath = path;
    *ctx_.personaLoaded = true;
    const std::string role = MemoryBank::roleFromPersona(ctx_.persona->name(), path);
    ensureDirectory(ctx_.stateDir);
    ctx_.persona->loadState(joinPath(ctx_.stateDir, role + ".state"));
    bindPersona();
    if (ctx_.knowledgeBase != nullptr) {
        ctx_.knowledgeBase->clearPersonaKnowledge();
        if (!ctx_.persona->knowledgeDir().empty()) {
            const std::string label =
                KnowledgeBase::personaLabelFromName(ctx_.persona->name());
            ctx_.knowledgeBase->loadPersonaKnowledge(ctx_.persona->knowledgeDir(),
                                                     label);
        }
    }
    if (ctx_.memoryBank != nullptr) {
        ctx_.memoryBank->switchRole(role);
        if (ctx_.memoryRole != nullptr) {
            *ctx_.memoryRole = role;
        }
        if (ctx_.promptBuilder != nullptr) {
            ctx_.promptBuilder->setMemoryBank(ctx_.memoryBank);
        }
        if (ctx_.generator != nullptr) {
            ctx_.generator->setMemoryBank(ctx_.memoryBank);
            if (ctx_.promptBuilder != nullptr) {
                ctx_.generator->setPromptBuilder(*ctx_.promptBuilder);
            }
        }
    }
    std::ostringstream oss;
    oss << "已切换角色: " << ctx_.persona->name()
        << " 好感度=" << ctx_.persona->affection()
        << " 状态=" << ctx_.persona->currentState();
    if (ctx_.knowledgeBase != nullptr) {
        oss << " 角色知识=" << ctx_.knowledgeBase->personaSentenceCount() << " 条";
    }
    return oss.str();
}

std::string DebugCommands::cmdPersonaCreate(const std::string& name,
                                            const std::string& personality) {
    const std::string stem = sanitizeFileStem(name);
    const std::string cleanedPersonality = trim(personality);
    if (stem.empty()) {
        return "角色名无效。";
    }
    if (cleanedPersonality.empty()) {
        return "人设不能为空。";
    }
    if (!ensureDirectory(ctx_.personaDir)) {
        return "无法创建角色目录: " + ctx_.personaDir;
    }
    const std::string path = joinPath(ctx_.personaDir, stem + ".txt");
    Persona created;
    created.setName(name);
    created.setPersonality(cleanedPersonality);
    created.setKnowledgePath("data");
    created.setKnowledgeDir(joinPath("data/knowledge/personas", stem));
    created.setAffection(50);
    created.setCurrentState("空闲");
    if (!created.save(path)) {
        return "写入角色失败: " + path;
    }
    return "已创建角色: " + stem + " path=" + path;
}

std::string DebugCommands::cmdPersonaDelete(const std::string& name) {
    const std::string path = resolvePersonaPath(name);
    if (path.empty()) {
        return "未找到角色: " + name;
    }
    if (ctx_.personaPath != nullptr && *ctx_.personaPath == path) {
        return "不能删除当前正在使用的角色: " + name;
    }
    if (std::remove(path.c_str()) != 0) {
        return "删除角色失败: " + path;
    }
    return "已删除角色: " + name;
}

std::string DebugCommands::cmdPersonaShow(const std::string& name) const {
    const std::string path = resolvePersonaPath(name);
    if (path.empty()) {
        return "未找到角色: " + name;
    }
    if (ctx_.persona != nullptr && ctx_.personaPath != nullptr &&
        ctx_.personaLoaded != nullptr && *ctx_.personaLoaded &&
        *ctx_.personaPath == path) {
        return ctx_.persona->formatFields();
    }
    Persona loaded;
    if (!loaded.loadPersona(path)) {
        return "加载角色失败: " + path;
    }
    return loaded.formatFields();
}

std::string DebugCommands::cmdPersonaEdit(const std::string& name,
                                         const std::string& field,
                                         const std::string& value) {
    const std::string path = resolvePersonaPath(name);
    if (path.empty()) {
        return "未找到角色: " + name;
    }
    Persona* target = nullptr;
    Persona loaded;
    const bool editingCurrent =
        ctx_.persona != nullptr && ctx_.personaPath != nullptr &&
        ctx_.personaLoaded != nullptr && *ctx_.personaLoaded &&
        *ctx_.personaPath == path;
    if (editingCurrent) {
        target = ctx_.persona;
    } else {
        if (!loaded.loadPersona(path)) {
            return "加载角色失败: " + path;
        }
        target = &loaded;
    }
    if (!target->setField(field, value)) {
        return "未知字段: " + field;
    }
    if (!target->save(path)) {
        return "保存角色失败: " + path;
    }
    if (editingCurrent) {
        bindPersona();
    }
    return "已修改 " + name + " " + field + "=" + value;
}

std::string DebugCommands::cmdLoreList() const {
    if (ctx_.lorebook == nullptr) {
        return "世界书未就绪。";
    }
    const std::map<std::string, std::string>& entries = ctx_.lorebook->entries();
    if (entries.empty()) {
        return "世界书: （无条目）";
    }
    std::ostringstream oss;
    oss << "世界书条目 " << entries.size() << " 条:";
    for (std::map<std::string, std::string>::const_iterator it = entries.begin();
         it != entries.end(); ++it) {
        oss << "\n- " << it->first << "=" << it->second;
    }
    return oss.str();
}

std::string DebugCommands::cmdLoreQuery(const std::string& keyword) const {
    if (ctx_.lorebook == nullptr) {
        return "世界书未就绪。";
    }
    const std::map<std::string, std::string>& entries = ctx_.lorebook->entries();
    std::map<std::string, std::string>::const_iterator exact = entries.find(keyword);
    if (exact != entries.end()) {
        return "世界书命中: " + exact->first + "=" + exact->second;
    }
    const std::vector<Lorebook::Match> hits = ctx_.lorebook->match(keyword);
    if (hits.empty()) {
        return "世界书未命中: " + keyword;
    }
    std::ostringstream oss;
    oss << "世界书命中 " << hits.size() << " 条:";
    for (std::size_t i = 0; i < hits.size(); ++i) {
        oss << "\n- " << hits[i].keyword << "=" << hits[i].lore;
    }
    return oss.str();
}

std::string DebugCommands::cmdMemorySearch(const std::string& query) const {
    if (ctx_.memoryBank == nullptr) {
        return "记忆库未就绪。";
    }
    const std::vector<MemoryBank::Hit> hits = ctx_.memoryBank->search(query, 3);
    std::ostringstream oss;
    oss << "记忆检索 query=[" << query << "] hits=" << hits.size();
    for (std::size_t i = 0; i < hits.size(); ++i) {
        oss << "\n[" << i << "] score=" << hits[i].score << " " << hits[i].text;
    }
    return oss.str();
}

std::string DebugCommands::cmdMemoryDump() const {
    if (ctx_.memoryBank == nullptr) {
        return "记忆库未就绪。";
    }
    std::ostringstream oss;
    oss << "角色记忆 " << ctx_.memoryBank->role() << " 共 "
        << ctx_.memoryBank->size() << " 条";
    for (std::size_t i = 0; i < ctx_.memoryBank->size(); ++i) {
        oss << "\n[" << i << "] " << ctx_.memoryBank->recordText(i);
    }
    const std::string hierarchy = ctx_.memoryBank->formatHierarchy();
    if (!hierarchy.empty()) {
        oss << "\n" << hierarchy;
    }
    return oss.str();
}

std::string DebugCommands::cmdMemoryLayer(MemoryBank::Layer layer) const {
    if (ctx_.memoryBank == nullptr) {
        return "记忆库未就绪。";
    }
    return ctx_.memoryBank->formatLayerDump(layer);
}

std::string DebugCommands::cmdMemoryCompress() {
    if (ctx_.memoryBank == nullptr) {
        return "记忆库未就绪。";
    }
    const bool changed = ctx_.memoryBank->compress();
    std::ostringstream oss;
    oss << (changed ? "已压缩记忆分层" : "记忆分层无需压缩")
        << " 热=" << ctx_.memoryBank->hotSize()
        << " 温=" << ctx_.memoryBank->warmSize()
        << " 冷=" << ctx_.memoryBank->coldSize()
        << " 已遗忘=" << ctx_.memoryBank->forgottenCount();
    return oss.str();
}

std::string DebugCommands::cmdMemorySummaryTest(const std::string& text) const {
    if (text.empty()) {
        return "用法: /memory summary_test <text>";
    }
    ILlmEngine* engine = ctx_.routerEngine != nullptr ? ctx_.routerEngine : ctx_.engine;
    MemorySummarizer summarizer(engine);
    const std::string warm = summarizer.summarizeWarm(text);
    const std::string cold = summarizer.summarizeCold(text);
    if (warm.empty() && cold.empty()) {
        return "摘要失败。";
    }
    std::ostringstream oss;
    oss << "温摘要(" << Tokenizer::splitUtf8Chars(warm).size() << "字): " << warm
        << "\n冷摘要(" << Tokenizer::splitUtf8Chars(cold).size() << "字): " << cold;
    return oss.str();
}

std::string DebugCommands::cmdMemoryClear() {
    if (ctx_.memoryBank == nullptr) {
        return "记忆库未就绪。";
    }
    ctx_.memoryBank->clear();
    return "已清空角色记忆: " + ctx_.memoryBank->role();
}

std::string DebugCommands::cmdState() const {
    if (ctx_.persona == nullptr || ctx_.personaLoaded == nullptr ||
        !(*ctx_.personaLoaded)) {
        return "当前无已加载角色。";
    }
    std::ostringstream oss;
    oss << "当前角色: " << ctx_.persona->name()
        << " 好感度=" << ctx_.persona->affection()
        << " 状态=" << ctx_.persona->currentState()
        << " 对话意愿=" << ctx_.persona->talkWillingness();
    return oss.str();
}

std::string DebugCommands::cmdStateShow() const {
    if (ctx_.persona == nullptr || ctx_.personaLoaded == nullptr ||
        !(*ctx_.personaLoaded)) {
        return "当前无已加载角色。";
    }
    std::ostringstream oss;
    oss << "自我认知:\n" << ctx_.persona->formatSelfAwarenessFields();
    return oss.str();
}

std::string DebugCommands::cmdStateWillingness() const {
    if (ctx_.persona == nullptr || ctx_.personaLoaded == nullptr ||
        !(*ctx_.personaLoaded)) {
        return "当前无已加载角色。";
    }
    std::ostringstream oss;
    oss << "对话意愿=" << ctx_.persona->talkWillingness();
    return oss.str();
}

std::string DebugCommands::cmdStateSetWillingness(int value) {
    if (ctx_.persona == nullptr || ctx_.personaLoaded == nullptr ||
        !(*ctx_.personaLoaded)) {
        return "当前无已加载角色。";
    }
    ctx_.persona->setTalkWillingness(value);
    if (ctx_.personaPath != nullptr) {
        ctx_.persona->save(*ctx_.personaPath);
    }
    bindPersona();
    std::ostringstream oss;
    oss << "已设置对话意愿=" << ctx_.persona->talkWillingness();
    return oss.str();
}

std::string DebugCommands::cmdStateResetWillingness() {
    return cmdStateSetWillingness(100);
}

std::string DebugCommands::cmdStateSetAffection(int value) {
    if (ctx_.persona == nullptr || ctx_.personaLoaded == nullptr ||
        !(*ctx_.personaLoaded)) {
        return "当前无已加载角色。";
    }
    ctx_.persona->setAffection(value);
    if (ctx_.personaPath != nullptr) {
        ctx_.persona->save(*ctx_.personaPath);
    }
    bindPersona();
    std::ostringstream oss;
    oss << "已设置好感度=" << ctx_.persona->affection();
    return oss.str();
}

std::string DebugCommands::cmdStateSetStatus(const std::string& value) {
    if (ctx_.persona == nullptr || ctx_.personaLoaded == nullptr ||
        !(*ctx_.personaLoaded)) {
        return "当前无已加载角色。";
    }
    ctx_.persona->setCurrentState(value);
    if (ctx_.personaPath != nullptr) {
        ctx_.persona->save(*ctx_.personaPath);
    }
    bindPersona();
    return "已设置状态=" + ctx_.persona->currentState();
}

std::string DebugCommands::cmdGame() const {
    if (ctx_.gameContext == nullptr) {
        return "游戏状态未就绪。";
    }
    if (ctx_.gameContext->empty()) {
        return "游戏状态: （未设置）";
    }
    std::ostringstream oss;
    oss << "游戏状态:\n"
        << "  时间: " << ctx_.gameContext->gameTime << "\n"
        << "  地点: " << ctx_.gameContext->npcLocation << "\n"
        << "  NPC状态: " << ctx_.gameContext->npcState << "\n"
        << "  玩家状态: " << ctx_.gameContext->playerState << "\n"
        << "  天气: " << ctx_.gameContext->weather << "\n"
        << "  事件: " << ctx_.gameContext->lastEvent;
    return oss.str();
}

std::string DebugCommands::cmdGameSet(const std::string& key, const std::string& value) {
    if (ctx_.gameContext == nullptr) {
        return "游戏状态未就绪。";
    }
    if (!ctx_.gameContext->setField(key, value)) {
        return "未知游戏状态字段: " + key +
               "（可用: gameTime/npcLocation/npcState/playerState/weather/lastEvent）";
    }
    if (ctx_.promptBuilder != nullptr) {
        ctx_.promptBuilder->setGameContext(*ctx_.gameContext);
    }
    if (ctx_.generator != nullptr) {
        ctx_.generator->setGameContext(*ctx_.gameContext);
    }
    if (ctx_.persona != nullptr && ctx_.personaLoaded != nullptr &&
        (*ctx_.personaLoaded)) {
        ctx_.persona->applyGameContext(*ctx_.gameContext);
        if (ctx_.personaPath != nullptr) {
            ctx_.persona->save(*ctx_.personaPath);
        }
        bindPersona();
    }
    std::string stored;
    ctx_.gameContext->getField(key, &stored);
    return "已设置 " + key + "=" + stored;
}

std::string DebugCommands::cmdGameClear() {
    if (ctx_.gameContext == nullptr) {
        return "游戏状态未就绪。";
    }
    ctx_.gameContext->clear();
    if (ctx_.promptBuilder != nullptr) {
        ctx_.promptBuilder->setGameContext(*ctx_.gameContext);
    }
    if (ctx_.generator != nullptr) {
        ctx_.generator->setGameContext(*ctx_.gameContext);
    }
    return "已清空游戏状态。";
}

std::string DebugCommands::cmdCacheClear() {
    if (ctx_.cache == nullptr) {
        return "缓存未就绪。";
    }
    ctx_.cache->clear();
    return "已清空缓存。";
}

std::string DebugCommands::cmdEmote(const std::string& mode) {
    if (ctx_.flags == nullptr) {
        return "功能开关未就绪。";
    }
    if (mode == "on") {
        ctx_.flags->enableEmote = true;
    } else if (mode == "off") {
        ctx_.flags->enableEmote = false;
    } else {
        return "用法: /emote on | /emote off";
    }
    if (ctx_.generator != nullptr) {
        ctx_.generator->setFlags(*ctx_.flags);
    } else if (ctx_.promptBuilder != nullptr) {
        ctx_.promptBuilder->setFlags(*ctx_.flags);
    }
    return std::string("动作描写=") + (ctx_.flags->enableEmote ? "on" : "off");
}

std::string DebugCommands::cmdJson(const std::string& mode) {
    if (ctx_.flags == nullptr) {
        return "功能开关未就绪。";
    }
    if (mode == "on") {
        ctx_.flags->enableJsonOutput = true;
    } else if (mode == "off") {
        ctx_.flags->enableJsonOutput = false;
    } else {
        return "用法: /json on | /json off";
    }
    if (ctx_.generator != nullptr) {
        ctx_.generator->setFlags(*ctx_.flags);
    } else if (ctx_.promptBuilder != nullptr) {
        ctx_.promptBuilder->setFlags(*ctx_.flags);
    }
    return std::string("JSON 输出=") + (ctx_.flags->enableJsonOutput ? "on" : "off");
}

std::string DebugCommands::cmdQueryRewrite(const std::string& text) const {
    if (text.empty()) {
        return "用法: /query rewrite <text>";
    }
    ILlmEngine* engine = ctx_.routerEngine != nullptr ? ctx_.routerEngine : ctx_.engine;
    QueryRewriter rewriter(engine);
    const std::string keywords = rewriter.rewrite(text);
    if (keywords.empty()) {
        return "查询重写失败。";
    }
    std::ostringstream oss;
    oss << "重写关键词: " << keywords;
    return oss.str();
}

void DebugCommands::bindPersona() {
    if (ctx_.promptBuilder != nullptr) {
        ctx_.promptBuilder->setPersona(ctx_.persona);
        if (ctx_.generator != nullptr) {
            ctx_.generator->setPromptBuilder(*ctx_.promptBuilder);
        }
    }
}

std::string DebugCommands::resolvePersonaPath(const std::string& name) const {
    const std::string stem = sanitizeFileStem(name);
    if (!stem.empty()) {
        const std::string direct = joinPath(ctx_.personaDir, stem + ".txt");
        std::ifstream in(direct.c_str());
        if (in.is_open()) {
            return direct;
        }
    }
    const std::vector<std::string> files = listTxtFiles(ctx_.personaDir);
    for (std::size_t i = 0; i < files.size(); ++i) {
        if (fileStem(files[i]) == name || fileStem(files[i]) == stem) {
            return joinPath(ctx_.personaDir, files[i]);
        }
        std::string storedName;
        const std::string path = joinPath(ctx_.personaDir, files[i]);
        if (readPersonaName(path, &storedName) && storedName == name) {
            return path;
        }
    }
    return std::string();
}

std::vector<std::string> DebugCommands::tokenize(const std::string& line) {
    std::vector<std::string> tokens;
    const std::string text = trim(line);
    std::string current;
    bool inQuotes = false;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '"') {
            inQuotes = !inQuotes;
            continue;
        }
        if (!inQuotes && (c == ' ' || c == '\t')) {
            if (!current.empty()) {
                tokens.push_back(current);
                current.clear();
            }
            continue;
        }
        current.push_back(c);
    }
    if (!current.empty()) {
        tokens.push_back(current);
    }
    return tokens;
}

std::string DebugCommands::trim(const std::string& text) {
    const std::string space = " \t\r\n";
    const std::size_t start = text.find_first_not_of(space);
    if (start == std::string::npos) {
        return std::string();
    }
    const std::size_t end = text.find_last_not_of(space);
    return text.substr(start, end - start + 1);
}

std::string DebugCommands::joinPath(const std::string& directory, const std::string& fileName) {
    if (directory.empty() || directory == ".") {
        return fileName;
    }
    const char last = directory[directory.size() - 1];
    if (last == '/' || last == '\\') {
        return directory + fileName;
    }
    return directory + "/" + fileName;
}

std::string DebugCommands::fileStem(const std::string& fileName) {
    std::string name = fileName;
    const std::size_t slash = name.find_last_of("/\\");
    if (slash != std::string::npos) {
        name = name.substr(slash + 1);
    }
    const std::size_t dot = name.find_last_of('.');
    if (dot != std::string::npos) {
        name = name.substr(0, dot);
    }
    return name;
}

std::string DebugCommands::sanitizeFileStem(const std::string& name) {
    std::string out;
    for (std::size_t i = 0; i < name.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(name[i]);
        if (std::isalnum(c) != 0 || c == '_' || c == '-') {
            out.push_back(static_cast<char>(std::tolower(c)));
        }
    }
    if (!out.empty() || name.empty()) {
        return out;
    }
    std::uint64_t hash = 1469598103934665603ULL;
    for (std::size_t i = 0; i < name.size(); ++i) {
        hash ^= static_cast<unsigned char>(name[i]);
        hash *= 1099511628211ULL;
    }
    std::ostringstream oss;
    oss << "npc_" << std::hex << hash;
    return oss.str();
}

std::vector<std::string> DebugCommands::listTxtFiles(const std::string& directory) {
    std::vector<std::string> files;
    DIR* dir = opendir(directory.c_str());
    if (dir == nullptr) {
        return files;
    }
    while (dirent* entry = readdir(dir)) {
        const std::string name = entry->d_name;
        if (name.empty() || name[0] == '.') {
            continue;
        }
        if (name.size() < 4) {
            continue;
        }
        if (name.compare(name.size() - 4, 4, ".txt") != 0) {
            continue;
        }
        files.push_back(name);
    }
    closedir(dir);
    std::sort(files.begin(), files.end());
    return files;
}

bool DebugCommands::ensureDirectory(const std::string& directory) {
    if (directory.empty() || directory == ".") {
        return true;
    }
    struct stat st;
    if (stat(directory.c_str(), &st) == 0) {
        return true;
    }
    if (makeDir(directory) == 0 || errno == EEXIST) {
        return true;
    }
    return false;
}

bool DebugCommands::readPersonaName(const std::string& path, std::string* nameOut) {
    if (nameOut == nullptr) {
        return false;
    }
    std::ifstream in(path.c_str());
    if (!in.is_open()) {
        return false;
    }
    std::string line;
    while (std::getline(in, line)) {
        const std::string cleaned = trim(line);
        if (cleaned.compare(0, 5, "name=") == 0) {
            *nameOut = trim(cleaned.substr(5));
            return true;
        }
    }
    return false;
}
