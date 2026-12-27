#include "Persona.h"

#include "AtomicFile.h"

#include <cctype>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace {

bool endsWithSentenceMark(const std::string& text) {
    if (text.empty()) {
        return false;
    }
    const char last = text[text.size() - 1];
    if (last == '.' || last == '!' || last == '?') {
        return true;
    }
    if (text.size() >= 3 && text.compare(text.size() - 3, 3, "。") == 0) {
        return true;
    }
    if (text.size() >= 3 && text.compare(text.size() - 3, 3, "！") == 0) {
        return true;
    }
    if (text.size() >= 3 && text.compare(text.size() - 3, 3, "？") == 0) {
        return true;
    }
    return false;
}

std::string ensurePeriod(const std::string& text) {
    if (text.empty() || endsWithSentenceMark(text)) {
        return text;
    }
    return text + "。";
}

}

const char* Persona::talkRefusedReply() {
    return "（NPC 挥了挥手）我还有点事，回头再聊。";
}

std::string Persona::talkRefusedReply(const std::string& name) {
    const std::string who = trim(name).empty() ? std::string("NPC") : trim(name);
    return "（" + who + " 挥了挥手）我还有点事，回头再聊。";
}

Persona::Persona()
    : currentState_("空闲"),
      affection_(50),
      initialAffection_(50),
      talkWillingness_(100),
      loaded_(false),
      explicitAffection_(false) {}

void Persona::resetFields() {
    name_.clear();
    age_.clear();
    gender_.clear();
    occupation_.clear();
    personality_.clear();
    speechStyle_.clear();
    catchphrase_.clear();
    background_.clear();
    goal_.clear();
    fear_.clear();
    tabooTopics_.clear();
    relationships_.clear();
    lifeMemories_.clear();
    mood_.clear();
    intellect_.clear();
    knowledgeScope_.clear();
    attitude_.clear();
    appearanceID_.clear();
    knowledgePath_.clear();
    knowledgeDir_.clear();
    currentState_ = "空闲";
    affection_ = 50;
    initialAffection_ = 50;
    talkWillingness_ = 100;
    explicitAffection_ = false;
}

bool Persona::loadPersona(const std::string& configPath) {
    if (configPath.empty()) {
        throw std::invalid_argument("Persona config path must not be empty");
    }
    configPath_ = configPath;
    loaded_ = false;
    resetFields();

    std::ifstream in(configPath.c_str());
    if (!in.is_open()) {
        return false;
    }

    std::string line;
    while (std::getline(in, line)) {
        const std::string cleaned = trim(line);
        if (edai::schema::isHeader(cleaned)) {
            const edai::schema::Header parsed = edai::schema::parseHeader(cleaned);
            if (!edai::schema::accepts(parsed, edai::schema::kPersonaName,
                                       kSchemaVersion)) {
                resetFields();
                return false;
            }
            continue;
        }
        if (cleaned.empty() || cleaned[0] == '#') {
            continue;
        }
        const std::size_t eq = cleaned.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        const std::string key = trim(cleaned.substr(0, eq));
        const std::string value = trim(cleaned.substr(eq + 1));
        applyKeyValue(key, value, true);
    }

    loaded_ = !name_.empty() || !personality_.empty();
    return loaded_;
}

bool Persona::save(const std::string& configPath) const {
    const std::string path = configPath.empty() ? configPath_ : configPath;
    if (path.empty()) {
        return false;
    }
    std::ostringstream out;
    out << edai::schema::header(edai::schema::kPersonaName, kSchemaVersion) << "\n";
    out << "name=" << name_ << "\n";
    if (!age_.empty()) {
        out << "age=" << age_ << "\n";
    }
    if (!gender_.empty()) {
        out << "gender=" << gender_ << "\n";
    }
    if (!occupation_.empty()) {
        out << "occupation=" << occupation_ << "\n";
    }
    out << "personality=" << personality_ << "\n";
    if (!speechStyle_.empty()) {
        out << "speechStyle=" << speechStyle_ << "\n";
    }
    if (!catchphrase_.empty()) {
        out << "catchphrase=" << catchphrase_ << "\n";
    }
    if (!background_.empty()) {
        out << "background=" << background_ << "\n";
    }
    if (!goal_.empty()) {
        out << "goal=" << goal_ << "\n";
    }
    if (!fear_.empty()) {
        out << "fear=" << fear_ << "\n";
    }
    if (!tabooTopics_.empty()) {
        out << "tabooTopics=" << tabooTopics_ << "\n";
    }
    if (!relationships_.empty()) {
        out << "relationships=" << relationships_ << "\n";
    }
    for (std::size_t i = 0; i < lifeMemories_.size(); ++i) {
        out << "life_memory=" << lifeMemories_[i] << "\n";
    }
    if (!intellect_.empty()) {
        out << "intellect=" << intellect_ << "\n";
    }
    if (!knowledgeScope_.empty()) {
        out << "knowledgeScope=" << knowledgeScope_ << "\n";
    }
    if (!attitude_.empty()) {
        out << "attitude=" << attitude_ << "\n";
    }
    if (!appearanceID_.empty()) {
        out << "appearanceID=" << appearanceID_ << "\n";
    }
    out << "initialAffection=" << initialAffection_ << "\n";
    out << "initialMood=" << mood_ << "\n";
    out << "talkWillingness=" << talkWillingness_ << "\n";
    out << "knowledge=" << knowledgePath_ << "\n";
    out << "knowledge_dir=" << knowledgeDir_ << "\n";
    // Runtime affection/state belong in the .state file, not the persona config.
    return edai::atomicWriteFile(path, out.str());
}

bool Persona::loadState(const std::string& statePath) {
    if (statePath.empty()) {
        return false;
    }
    std::ifstream in(statePath.c_str());
    if (!in.is_open()) {
        return false;
    }
    std::string line;
    bool loaded = false;
    while (std::getline(in, line)) {
        const std::string cleaned = trim(line);
        if (edai::schema::isHeader(cleaned)) {
            const edai::schema::Header parsed = edai::schema::parseHeader(cleaned);
            if (!edai::schema::accepts(parsed, edai::schema::kPersonaStateName,
                                       edai::schema::kPersonaState)) {
                return false;
            }
            continue;
        }
        if (cleaned.empty() || cleaned[0] == '#') {
            continue;
        }
        const std::size_t eq = cleaned.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        const std::string key = trim(cleaned.substr(0, eq));
        const std::string value = trim(cleaned.substr(eq + 1));
        if (key == "affection" || key == "state" || key == "currentState" ||
            key == "talkWillingness" || key == "willingness" || key == "mood") {
            loaded = applyKeyValue(key, value, true) || loaded;
        }
    }
    return loaded;
}

bool Persona::saveState(const std::string& statePath) const {
    if (statePath.empty()) {
        return false;
    }
    std::ostringstream out;
    out << edai::schema::header(edai::schema::kPersonaStateName,
                                edai::schema::kPersonaState)
        << "\n";
    out << "affection=" << affection_ << "\n";
    out << "state=" << currentState_ << "\n";
    out << "talkWillingness=" << talkWillingness_ << "\n";
    if (!mood_.empty()) {
        out << "mood=" << mood_ << "\n";
    }
    return edai::atomicWriteFile(statePath, out.str());
}

bool Persona::setField(const std::string& field, const std::string& value) {
    return applyKeyValue(field, trim(value), false);
}

void Persona::setName(const std::string& name) {
    name_ = trim(name);
}

void Persona::setPersonality(const std::string& personality) {
    personality_ = trim(personality);
}

void Persona::setKnowledgePath(const std::string& path) {
    knowledgePath_ = trim(path);
}

void Persona::setKnowledgeDir(const std::string& path) {
    knowledgeDir_ = trim(path);
}

void Persona::setAffection(int value) {
    affection_ = clampAffection(value);
}

void Persona::setCurrentState(const std::string& state) {
    const std::string cleaned = trim(state);
    currentState_ = cleaned.empty() ? std::string("空闲") : cleaned;
}

void Persona::setTalkWillingness(int value) {
    talkWillingness_ = clampWillingness(value);
}

void Persona::setAppearanceID(const std::string& appearanceID) {
    appearanceID_ = trim(appearanceID);
}

void Persona::addAffection(int delta) {
    affection_ = clampAffection(affection_ + delta);
}

void Persona::applyUserInput(const std::string& userInput) {
    if (userInput.find("送你礼物") != std::string::npos ||
        userInput.find("送你一份礼物") != std::string::npos ||
        userInput.find("这是礼物") != std::string::npos) {
        addAffection(10);
    }
    if (userInput.find("开战") != std::string::npos ||
        userInput.find("战斗") != std::string::npos ||
        userInput.find("动手") != std::string::npos) {
        currentState_ = "战斗中";
    } else if (userInput.find("停手") != std::string::npos ||
               userInput.find("休息") != std::string::npos ||
               userInput.find("讲和") != std::string::npos) {
        currentState_ = "空闲";
    }
}

void Persona::applyGameContext(const GameContext& gameContext) {
    // The engine owns npcState; mirror it into the persona state machine so
    // rest/battle states keep driving talk willingness as before.
    if (!gameContext.npcState.empty()) {
        setCurrentState(gameContext.npcState);
    }
}

void Persona::applyTalkTurn(const std::string& emotion) {
    int delta = 5;
    if (isBattleOrRestState(currentState_)) {
        delta = 30;
    }
    if (emotion == "愤怒" || emotion == "恐惧") {
        delta += 20;
    }
    talkWillingness_ = clampWillingness(talkWillingness_ - delta);
}

const std::string& Persona::name() const {
    return name_;
}

const std::string& Persona::personality() const {
    return personality_;
}

const std::string& Persona::knowledgePath() const {
    return knowledgePath_;
}

const std::string& Persona::knowledgeDir() const {
    return knowledgeDir_;
}

const std::string& Persona::configPath() const {
    return configPath_;
}

int Persona::affection() const {
    return affection_;
}

int Persona::initialAffection() const {
    return initialAffection_;
}

int Persona::talkWillingness() const {
    return talkWillingness_;
}

const std::string& Persona::currentState() const {
    return currentState_;
}

const std::string& Persona::getAge() const {
    return age_;
}

const std::string& Persona::getGender() const {
    return gender_;
}

const std::string& Persona::getOccupation() const {
    return occupation_;
}

const std::string& Persona::getSpeechStyle() const {
    return speechStyle_;
}

const std::string& Persona::getCatchphrase() const {
    return catchphrase_;
}

const std::string& Persona::getBackground() const {
    return background_;
}

const std::string& Persona::getGoal() const {
    return goal_;
}

const std::string& Persona::getFear() const {
    return fear_;
}

const std::string& Persona::getTabooTopics() const {
    return tabooTopics_;
}

const std::string& Persona::getRelationships() const {
    return relationships_;
}

const std::string& Persona::getMood() const {
    return mood_;
}

const std::string& Persona::getIntellect() const {
    return intellect_;
}

const std::string& Persona::getKnowledgeScope() const {
    return knowledgeScope_;
}

const std::string& Persona::getAttitude() const {
    return attitude_;
}

const std::string& Persona::appearanceID() const {
    return appearanceID_;
}

const std::vector<std::string>& Persona::lifeMemories() const {
    return lifeMemories_;
}

std::string Persona::systemPrompt() const {
    if (!personality_.empty()) {
        return personality_;
    }
    return defaultSystemPrompt();
}

std::string Persona::stateSnippet() const {
    std::ostringstream oss;
    oss << "当前好感度：" << affection_ << "，状态：" << currentState_;
    if (!mood_.empty()) {
        oss << "，情绪：" << mood_;
    }
    oss << "，对话意愿：" << talkWillingness_ << "。";
    return oss.str();
}

std::string Persona::willingnessSnippet() const {
    if (talkWillingness_ >= 60) {
        return "你心情不错，愿意多聊几句。";
    }
    if (talkWillingness_ >= 30) {
        return "你有点累了，想快点结束对话。";
    }
    return "你已经很不耐烦，请简短回应或者拒绝继续交谈。";
}

std::string Persona::autoEndHint() const {
    if (talkWillingness_ >= 60) {
        return std::string();
    }
    if (talkWillingness_ >= 20) {
        return "你已经有些疲惫。如果话题告一段落，请主动找理由结束对话（例如：'我该去干活了'、'天色不早了'、'改天再聊'），不要生硬地沉默。";
    }
    if (talkWillingness_ >= 10) {
        return "你很不耐烦，请直接用一两句话收尾，不要再展开新话题。";
    }
    return std::string();
}

std::string Persona::formatSelfAwareness() const {
    std::ostringstream oss;
    bool wrote = false;
    if (!intellect_.empty()) {
        oss << "智力：" << ensurePeriod(intellect_);
        wrote = true;
    }
    if (!knowledgeScope_.empty()) {
        if (wrote) {
            oss << "\n";
        }
        oss << "知识边界：" << ensurePeriod(knowledgeScope_);
        wrote = true;
    }
    if (!attitude_.empty()) {
        if (wrote) {
            oss << "\n";
        }
        oss << "态度：" << ensurePeriod(attitude_);
        wrote = true;
    }
    if (wrote) {
        oss << "\n";
    }
    oss << "严格遵守你的自我认知。如果当前对话对象问的问题超出了你的 knowledgeScope，绝对不要给出全知全能的正确回答。请以符合你 intellect 和 attitude 的口吻无知、敷衍或傲慢地回应。";
    return oss.str();
}

std::string Persona::formatStablePrompt() const {
    std::ostringstream oss;
    bool wrote = false;

    std::string basic;
    if (!name_.empty()) {
        basic += "姓名：" + name_;
    }
    if (!age_.empty()) {
        if (!basic.empty()) {
            basic += "，";
        }
        basic += "年龄：" + age_;
    }
    if (!occupation_.empty()) {
        if (!basic.empty()) {
            basic += "，";
        }
        basic += "职业：" + occupation_;
    }
    if (!gender_.empty()) {
        if (!basic.empty()) {
            basic += "，";
        }
        basic += "性别：" + gender_;
    }
    if (!basic.empty()) {
        oss << "你是" << (name_.empty() ? std::string("这个角色") : name_)
            << "。" << ensurePeriod(basic);
        wrote = true;
    }

    if (!personality_.empty()) {
        if (wrote) {
            oss << "\n";
        }
        oss << personality_;
        wrote = true;
    }
    if (!speechStyle_.empty()) {
        if (wrote) {
            oss << "\n";
        }
        oss << "说话风格：" << ensurePeriod(speechStyle_);
        wrote = true;
    }
    if (!catchphrase_.empty()) {
        if (wrote) {
            oss << "\n";
        }
        oss << "口头禅：" << ensurePeriod(catchphrase_);
        wrote = true;
    }

    const std::string awareness = formatSelfAwareness();
    if (!awareness.empty()) {
        if (wrote) {
            oss << "\n";
        }
        oss << awareness;
        wrote = true;
    }

    if (!background_.empty()) {
        if (wrote) {
            oss << "\n";
        }
        oss << "背景：" << ensurePeriod(background_);
        wrote = true;
    }
    if (!goal_.empty()) {
        if (wrote) {
            oss << "\n";
        }
        oss << "目标：" << ensurePeriod(goal_);
        wrote = true;
    }
    if (!fear_.empty()) {
        if (wrote) {
            oss << "\n";
        }
        oss << "顾虑：" << ensurePeriod(fear_);
        wrote = true;
    }

    if (!relationships_.empty()) {
        if (wrote) {
            oss << "\n";
        }
        oss << "关系：" << ensurePeriod(relationships_);
        wrote = true;
    }

    if (!tabooTopics_.empty()) {
        if (wrote) {
            oss << "\n";
        }
        oss << "以下话题你不愿意主动提起：" << ensurePeriod(tabooTopics_);
        wrote = true;
    }

    return oss.str();
}

std::string Persona::formatStatePrompt() const {
    std::ostringstream oss;
    oss << stateSnippet();
    oss << "\n" << willingnessSnippet();
    const std::string endHint = autoEndHint();
    if (!endHint.empty()) {
        oss << "\n" << endHint;
    }
    return oss.str();
}

std::string Persona::formatStructuredPrompt() const {
    const std::string stable = formatStablePrompt();
    const std::string state = formatStatePrompt();
    if (state.empty()) {
        return stable;
    }
    if (stable.empty()) {
        return state;
    }
    return stable + "\n" + state;
}

std::string Persona::formatFields() const {
    std::ostringstream oss;
    oss << "name=" << name_ << "\n";
    oss << "age=" << age_ << "\n";
    oss << "gender=" << gender_ << "\n";
    oss << "occupation=" << occupation_ << "\n";
    oss << "personality=" << personality_ << "\n";
    oss << "speechStyle=" << speechStyle_ << "\n";
    oss << "catchphrase=" << catchphrase_ << "\n";
    oss << "background=" << background_ << "\n";
    oss << "goal=" << goal_ << "\n";
    oss << "fear=" << fear_ << "\n";
    oss << "tabooTopics=" << tabooTopics_ << "\n";
    oss << "relationships=" << relationships_ << "\n";
    for (std::size_t i = 0; i < lifeMemories_.size(); ++i) {
        oss << "life_memory=" << lifeMemories_[i] << "\n";
    }
    oss << "intellect=" << intellect_ << "\n";
    oss << "knowledgeScope=" << knowledgeScope_ << "\n";
    oss << "attitude=" << attitude_ << "\n";
    oss << "appearanceID=" << appearanceID_ << "\n";
    oss << "initialAffection=" << initialAffection_ << "\n";
    oss << "initialMood=" << mood_ << "\n";
    oss << "talkWillingness=" << talkWillingness_ << "\n";
    oss << "knowledge=" << knowledgePath_ << "\n";
    oss << "knowledge_dir=" << knowledgeDir_ << "\n";
    oss << "affection=" << affection_ << "\n";
    oss << "state=" << currentState_;
    return oss.str();
}

std::string Persona::formatSelfAwarenessFields() const {
    std::ostringstream oss;
    oss << "intellect=" << intellect_ << "\n";
    oss << "knowledgeScope=" << knowledgeScope_ << "\n";
    oss << "attitude=" << attitude_ << "\n";
    oss << "talkWillingness=" << talkWillingness_;
    return oss.str();
}

bool Persona::loaded() const {
    return loaded_;
}

bool Persona::refusesTalk() const {
    return talkWillingness_ < 10;
}

bool Persona::applyKeyValue(const std::string& key, const std::string& value, bool fromFile) {
    const std::string normalized = normalizeKey(key);
    if (normalized.empty()) {
        return false;
    }
    if (normalized == "name") {
        name_ = value;
        return true;
    }
    if (normalized == "age") {
        age_ = value;
        return true;
    }
    if (normalized == "gender") {
        gender_ = value;
        return true;
    }
    if (normalized == "occupation") {
        occupation_ = value;
        return true;
    }
    if (normalized == "personality") {
        personality_ = value;
        return true;
    }
    if (normalized == "speechstyle") {
        speechStyle_ = value;
        return true;
    }
    if (normalized == "catchphrase") {
        catchphrase_ = value;
        return true;
    }
    if (normalized == "background") {
        background_ = value;
        return true;
    }
    if (normalized == "goal") {
        goal_ = value;
        return true;
    }
    if (normalized == "fear") {
        fear_ = value;
        return true;
    }
    if (normalized == "tabootopics") {
        tabooTopics_ = value;
        return true;
    }
    if (normalized == "relationships") {
        relationships_ = value;
        return true;
    }
    if (normalized == "lifememory" || normalized == "lifememories") {
        if (!value.empty()) {
            lifeMemories_.push_back(value);
        }
        return true;
    }
    if (normalized == "intellect") {
        intellect_ = value;
        return true;
    }
    if (normalized == "knowledgescope") {
        knowledgeScope_ = value;
        return true;
    }
    if (normalized == "attitude") {
        attitude_ = value;
        return true;
    }
    if (normalized == "appearanceid" || normalized == "appearance") {
        appearanceID_ = value;
        return true;
    }
    if (normalized == "initialmood" || normalized == "mood") {
        mood_ = value;
        return true;
    }
    if (normalized == "knowledge") {
        knowledgePath_ = value;
        return true;
    }
    if (normalized == "knowledgedir") {
        knowledgeDir_ = value;
        return true;
    }
    if (normalized == "state" || normalized == "currentstate") {
        currentState_ = value.empty() ? std::string("空闲") : value;
        return true;
    }
    if (normalized == "affection") {
        int parsed = 50;
        if (parseInt(value, &parsed)) {
            affection_ = clampAffection(parsed);
            explicitAffection_ = true;
            return true;
        }
        return false;
    }
    if (normalized == "initialaffection") {
        int parsed = 50;
        if (parseInt(value, &parsed)) {
            initialAffection_ = clampAffection(parsed);
            if (fromFile && !explicitAffection_) {
                affection_ = initialAffection_;
            }
            return true;
        }
        return false;
    }
    if (normalized == "talkwillingness" || normalized == "willingness") {
        int parsed = 100;
        if (parseInt(value, &parsed)) {
            talkWillingness_ = clampWillingness(parsed);
            return true;
        }
        return false;
    }
    return false;
}

std::string Persona::trim(const std::string& text) {
    const std::string space = " \t\r\n";
    const std::size_t start = text.find_first_not_of(space);
    if (start == std::string::npos) {
        return std::string();
    }
    const std::size_t end = text.find_last_not_of(space);
    return text.substr(start, end - start + 1);
}

std::string Persona::normalizeKey(const std::string& key) {
    std::string out;
    for (std::size_t i = 0; i < key.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(key[i]);
        if (c == '_' || c == '-') {
            continue;
        }
        out.push_back(static_cast<char>(std::tolower(c)));
    }
    return out;
}

std::string Persona::defaultSystemPrompt() {
    return "你是一个游戏里的智能NPC助手。请用自然、口语化的中文和当前对话对象说话。"
           "回答必须依据下面的「参考资料」；资料不够就直说不知道，不要编造设定或剧情。"
           "每次只回答当前对话对象这一句，不要自我介绍，不要列条目。";
}

int Persona::clampAffection(int value) {
    if (value < 0) {
        return 0;
    }
    if (value > 100) {
        return 100;
    }
    return value;
}

int Persona::clampWillingness(int value) {
    if (value < 0) {
        return 0;
    }
    if (value > 100) {
        return 100;
    }
    return value;
}

bool Persona::isBattleOrRestState(const std::string& state) {
    return state.find("战斗") != std::string::npos ||
           state.find("休息") != std::string::npos;
}

bool Persona::parseInt(const std::string& text, int* out) {
    if (out == nullptr || text.empty()) {
        return false;
    }
    std::istringstream iss(text);
    int parsed = 0;
    if (!(iss >> parsed)) {
        return false;
    }
    *out = parsed;
    return true;
}
