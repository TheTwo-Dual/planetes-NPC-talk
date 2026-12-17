


#include "EnhancedDialogueAI.h"


// ============================ 内存监控类实现 ============================
MemoryMonitor::MemoryMonitor() {
    initialMemory = getCurrentMemoryUsage();
}

size_t MemoryMonitor::getCurrentMemoryUsage() {
    return platform::getCurrentMemoryUsage();
}


void MemoryMonitor::recordComponentMemory(const string& component, size_t size) {
    componentMemory[component] = size;
}

void MemoryMonitor::generateMemoryReport() {
    size_t currentMemory = getCurrentMemoryUsage();
    size_t totalUsed = currentMemory - initialMemory;
    
    cout << "\n=== 内存使用报告 ===" << endl;
    cout << "初始内存: " << formatMemorySize(initialMemory) << endl;
    cout << "当前内存: " << formatMemorySize(currentMemory) << endl;
    cout << "总使用内存: " << formatMemorySize(totalUsed) << endl;
    
    if (!componentMemory.empty()) {
        cout << "\n组件内存使用:" << endl;
        for (const auto& entry : componentMemory) {
            cout << "  " << entry.first << ": " << formatMemorySize(entry.second) << endl;
        }
    }
    
    // 检查内存泄漏迹象
    if (totalUsed > 100 * 1024 * 1024) { // 100MB
        cout << "⚠️  警告: 内存使用较高，可能存在内存泄漏" << endl;
    }
}

string MemoryMonitor::formatMemorySize(size_t bytes) {
    const char* sizes[] = {"B", "KB", "MB", "GB"};
    int order = 0;
    double size = bytes;
    while (size >= 1024 && order < 3) {
        order++;
        size /= 1024;
    }
    stringstream ss;
    ss << fixed << setprecision(2) << size << " " << sizes[order];
    return ss.str();
}

// ============================ 备份系统类实现 ============================
BackupSystem::BackupSystem() : backupFolder("backups"), maxBackups(10) {
    createBackupFolder();
}

void BackupSystem::createBackupFolder() {
    try {
        if (!fs::exists(backupFolder)) {
            fs::create_directory(backupFolder);
        }
    } catch (const fs::filesystem_error& e) {
        cerr << "创建备份文件夹失败: " << e.what() << endl;
    }
}

bool BackupSystem::createBackup(const string& description) {
    try {
        // 创建带时间戳的备份文件夹
        time_t now = time(nullptr);
        tm* local = localtime(&now);
        char timestamp[100];
        strftime(timestamp, sizeof(timestamp), "%Y%m%d_%H%M%S", local);
        
        string backupName = string(timestamp);
        if (!description.empty()) {
            backupName += "_" + sanitizeFilename(description);
        }
        
        string backupPath = backupFolder + "/" + backupName;
        fs::create_directory(backupPath);
        
        // 备份关键文件
        vector<string> filesToBackup = {
            "knowledge.dat", "frequency.dat", "ai_config.cfg", "qtable.dat"
        };
        
        for (const string& file : filesToBackup) {
            if (fs::exists(file)) {
                fs::copy(file, backupPath + "/" + file);
            }
        }
        
        // 备份用户配置文件
        for (const auto& entry : fs::directory_iterator(".")) {
            if (entry.is_regular_file()) {
                string filename = entry.path().filename().string();
                if (filename.find("user_profile_") == 0 && filename.find(".dat") != string::npos) {
                    fs::copy(filename, backupPath + "/" + filename);
                }
            }
        }
        
        cout << "备份创建成功: " << backupName << endl;
        cleanupOldBackups();
        return true;
        
    } catch (const fs::filesystem_error& e) {
        cerr << "备份失败: " << e.what() << endl;
        return false;
    } catch (const exception& e) {
        cerr << "备份过程中发生错误: " << e.what() << endl;
        return false;
    }
}

void BackupSystem::cleanupOldBackups() {
    try {
        vector<string> backups;
        for (const auto& entry : fs::directory_iterator(backupFolder)) {
            if (entry.is_directory()) {
                backups.push_back(entry.path().filename().string());
            }
        }
        
        sort(backups.begin(), backups.end());
        
        if (backups.size() > maxBackups) {
            int toDelete = backups.size() - maxBackups;
            for (int i = 0; i < toDelete; i++) {
                fs::remove_all(backupFolder + "/" + backups[i]);
                cout << "删除旧备份: " << backups[i] << endl;
            }
        }
    } catch (const fs::filesystem_error& e) {
        cerr << "清理旧备份失败: " << e.what() << endl;
    }
}

void BackupSystem::listBackups() {
    try {
        cout << "\n=== 可用备份 ===" << endl;
        int count = 0;
        for (const auto& entry : fs::directory_iterator(backupFolder)) {
            if (entry.is_directory()) {
                string backupName = entry.path().filename().string();
                auto ftime = fs::last_write_time(entry);
                cout << ++count << ". " << backupName << endl;
            }
        }
        if (count == 0) {
            cout << "没有找到备份" << endl;
        }
    } catch (const fs::filesystem_error& e) {
        cerr << "列出备份失败: " << e.what() << endl;
    }
}

bool BackupSystem::restoreBackup(const string& backupName) {
    try {
        string backupPath = backupFolder + "/" + backupName;
        if (!fs::exists(backupPath)) {
            cerr << "备份不存在: " << backupName << endl;
            return false;
        }
        
        // 创建恢复前的备份
        createBackup("pre_restore");
        
        // 恢复文件
        for (const auto& entry : fs::directory_iterator(backupPath)) {
            if (entry.is_regular_file()) {
                string filename = entry.path().filename().string();
                fs::copy(entry.path(), filename, fs::copy_options::overwrite_existing);
                cout << "恢复文件: " << filename << endl;
            }
        }
        
        cout << "备份恢复成功: " << backupName << endl;
        return true;
        
    } catch (const fs::filesystem_error& e) {
        cerr << "恢复备份失败: " << e.what() << endl;
        return false;
    }
}

string BackupSystem::sanitizeFilename(const string& name) {
    string result = name;
    for (char& c : result) {
        if (!isalnum(c) && c != '_' && c != '-') {
            c = '_';
        }
    }
    return result;
}

// ============================ 输入验证类实现 ============================
InputValidator::ValidationResult InputValidator::validateInput(const string& input, int maxLength) {
    ValidationResult result;
    result.sanitizedInput = input;
    
    // 长度检查
    if (input.empty()) {
        result.isValid = false;
        result.errorMessage = "输入不能为空";
        return result;
    }
    
    if (input.length() > maxLength) {
        result.isValid = false;
        result.errorMessage = "输入过长，请缩短内容（最大" + to_string(maxLength) + "字符）";
        return result;
    }
    
    // 危险字符检查
    if (containsDangerousCharacters(input)) {
        result.isValid = false;
        result.errorMessage = "输入包含危险字符";
        return result;
    }
    
    // SQL注入模式检查（简单版本）
    if (containsSQLInjectionPatterns(input)) {
        result.isValid = false;
        result.errorMessage = "输入包含可疑模式";
        return result;
    }
    
    // 脚本注入检查
    if (containsScriptInjectionPatterns(input)) {
        result.isValid = false;
        result.errorMessage = "输入包含脚本注入风险";
        return result;
    }
    
    // 清理输入
    result.sanitizedInput = sanitizeInput(input);
    result.isValid = true;
    return result;
}

bool InputValidator::containsDangerousCharacters(const string& input) {
    // 检查系统命令危险字符
    vector<string> dangerousPatterns = {
        "|", "&", ";", "`", "$", "(", ")", "{", "}", "[", "]", ">", "<", "~"
    };
    
    for (const string& pattern : dangerousPatterns) {
        if (input.find(pattern) != string::npos) {
            return true;
        }
    }
    return false;
}

bool InputValidator::containsSQLInjectionPatterns(const string& input) {
    vector<string> sqlPatterns = {
        "DROP TABLE", "DELETE FROM", "INSERT INTO", "UPDATE ", "SELECT *", 
        "UNION SELECT", "OR 1=1", "--", "/*", "*/", "xp_", "sp_"
    };
    
    string upperInput = input;
    transform(upperInput.begin(), upperInput.end(), upperInput.begin(), ::toupper);
    
    for (const string& pattern : sqlPatterns) {
        if (upperInput.find(pattern) != string::npos) {
            return true;
        }
    }
    return false;
}

bool InputValidator::containsScriptInjectionPatterns(const string& input) {
    vector<string> scriptPatterns = {
        "<script", "javascript:", "onload=", "onerror=", "onclick=",
        "eval(", "alert(", "document.cookie", "window.location"
    };
    
    string lowerInput = input;
    transform(lowerInput.begin(), lowerInput.end(), lowerInput.begin(), ::tolower);
    
    for (const string& pattern : scriptPatterns) {
        if (lowerInput.find(pattern) != string::npos) {
            return true;
        }
    }
    return false;
}

string InputValidator::sanitizeInput(const string& input) {
    string result = input;
    
    // 移除多余的空格
    result = regex_replace(result, regex("\\s+"), " ");
    
    // 修剪首尾空格
    size_t start = result.find_first_not_of(" \t\n\r");
    if (start == string::npos) return "";
    size_t end = result.find_last_not_of(" \t\n\r");
    result = result.substr(start, end - start + 1);
    
    return result;
}

// ============================ 错误处理类实现 ============================
ErrorHandler::ErrorHandler() : errorCount(0) {
    errorLog.open("error_log.txt", ios::app);
    if (errorLog.is_open()) {
        errorLog << "\n=== 会话开始: " << getCurrentTime() << " ===" << endl;
    }
}

ErrorHandler::~ErrorHandler() {
    if (errorLog.is_open()) {
        errorLog << "=== 会话结束，总错误数: " << errorCount << " ===" << endl;
        errorLog.close();
    }
}

void ErrorHandler::logError(const string& component, const string& operation, 
              const string& errorMessage, ErrorSeverity severity) {
    errorCount++;
    
    string severityStr;
    switch (severity) {
        case LOW: severityStr = "低"; break;
        case MEDIUM: severityStr = "中"; break;
        case HIGH: severityStr = "高"; break;
        case CRITICAL: severityStr = "严重"; break;
    }
    
    string logEntry = "[" + getCurrentTime() + "] [" + severityStr + "] " +
                     component + "::" + operation + " - " + errorMessage;
    
    // 输出到控制台（严重错误用红色）
    if (severity >= HIGH) {
        setColor(12); // 红色
        cerr << "❌ 错误: " << errorMessage << " (组件: " << component << ")" << endl;
        resetColor();
    } else {
        cerr << "⚠️  警告: " << errorMessage << " (组件: " << component << ")" << endl;
    }
    
    // 写入日志文件
    if (errorLog.is_open()) {
        errorLog << logEntry << endl;
    }
    
    // 严重错误可能需要特殊处理
    if (severity == CRITICAL) {
        handleCriticalError(component, errorMessage);
    }
}

void ErrorHandler::handleCriticalError(const string& component, const string& errorMessage) {
    cerr << "💥 严重错误在 " << component << ": " << errorMessage << endl;
    cerr << "系统将尝试继续运行，但建议重启程序" << endl;
}

int ErrorHandler::getErrorCount() const {
    return errorCount;
}

void ErrorHandler::generateErrorReport() {
    cout << "\n=== 错误统计 ===" << endl;
    cout << "总错误数: " << errorCount << endl;
    
    if (errorLog.is_open()) {
        cout << "详细错误日志已保存到 error_log.txt" << endl;
    }
}

string ErrorHandler::getCurrentTime() {
    time_t now = time(nullptr);
    tm* local = localtime(&now);
    char buffer[100];
    strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", local);
    return string(buffer);
}

void ErrorHandler::setColor(int color) {
    platform::setColor(color);
}


void ErrorHandler::resetColor() {
    platform::resetColor();
}


// ============================ 文本处理工具实现 ============================
string TextUtils::toLower(const string& str) {
    try {
        string result = str;
        transform(result.begin(), result.end(), result.begin(), ::tolower);
        return result;
    } catch (const exception& e) {
        throw runtime_error("大小写转换失败: " + string(e.what()));
    }
}

string TextUtils::trim(const string& str) {
    try {
        size_t start = str.find_first_not_of(" \t\n\r");
        if (start == string::npos) return "";
        size_t end = str.find_last_not_of(" \t\n\r");
        return str.substr(start, end - start + 1);
    } catch (const exception& e) {
        throw runtime_error("字符串修剪失败: " + string(e.what()));
    }
}

vector<string> TextUtils::split(const string& str, char delimiter) {
    try {
        vector<string> result;
        stringstream ss(str);
        string item;
        while (getline(ss, item, delimiter)) {
            item = trim(item);
            if (!item.empty()) {
                result.push_back(item);
            }
        }
        return result;
    } catch (const exception& e) {
        throw runtime_error("字符串分割失败: " + string(e.what()));
    }
}

vector<string> TextUtils::tokenize(const string& text) {
    try {
        vector<string> tokens;
        stringstream ss(text);
        string token;
        while (ss >> token) {
            token.erase(remove_if(token.begin(), token.end(), 
                [](char c) { return ispunct(c); }), token.end());
            if (!token.empty()) {
                tokens.push_back(toLower(token));
            }
        }
        return tokens;
    } catch (const exception& e) {
        throw runtime_error("文本分词失败: " + string(e.what()));
    }
}

bool TextUtils::contains(const string& str, const string& substr) {
    try {
        return str.find(substr) != string::npos;
    } catch (const exception& e) {
        throw runtime_error("字符串包含检查失败: " + string(e.what()));
    }
}

string TextUtils::join(const vector<string>& elements, const string& delimiter) {
    try {
        if (elements.empty()) return "";
        ostringstream os;
        for (size_t i = 0; i < elements.size(); ++i) {
            if (i > 0) os << delimiter;
            os << elements[i];
        }
        return os.str();
    } catch (const exception& e) {
        throw runtime_error("字符串连接失败: " + string(e.what()));
    }
}

void TextUtils::replace(string& str, const string& from, const string& to) {
    try {
        size_t start_pos = str.find(from);
        if (start_pos != string::npos) {
            str.replace(start_pos, from.length(), to);
        }
    } catch (const exception& e) {
        throw runtime_error("字符串替换失败: " + string(e.what()));
    }
}

// ============================ 工具函数实现 ============================
void clearScreen() {
    platform::clearScreen();
}


void delay(int seconds) {
    try {
        this_thread::sleep_for(chrono::seconds(seconds));
    } catch (const exception& e) {
        cerr << "延时失败: " << e.what() << endl;
    }
}

void showMessage(const string& message, int seconds) {
    try {
        clearScreen();
        cout << message << endl;
        delay(seconds);
    } catch (const exception& e) {
        cerr << "显示消息失败: " << e.what() << endl;
    }
}

void setColor(int color) {
    platform::setColor(color);
}


void resetColor() {
    platform::resetColor();
}


// ============================ 配置系统实现 ============================
ConfigurationManager::ConfigurationManager(ErrorHandler& eh) : errorHandler(eh), configFile("ai_config.cfg") {
    loadConfig();
}

void ConfigurationManager::loadConfig() {
    try {
        ifstream file(configFile);
        if (!file.is_open()) {
            errorHandler.logError("ConfigurationManager", "loadConfig", 
                                "配置文件不存在，创建默认配置", ErrorHandler::LOW);
            createDefaultConfig();
            return;
        }
        
        string line;
        int lineNum = 0;
        while (getline(file, line)) {
            lineNum++;
            line = TextUtils::trim(line);
            if (line.empty() || line[0] == '#') continue;
            
            vector<string> parts = TextUtils::split(line, '=');
            if (parts.size() == 2) {
                config[TextUtils::trim(parts[0])] = TextUtils::trim(parts[1]);
            } else {
                errorHandler.logError("ConfigurationManager", "loadConfig",
                                    "配置文件第" + to_string(lineNum) + "行格式错误", 
                                    ErrorHandler::MEDIUM);
            }
        }
        file.close();
        
    } catch (const exception& e) {
        errorHandler.logError("ConfigurationManager", "loadConfig",
                            string("加载配置失败: ") + e.what(), 
                            ErrorHandler::HIGH);
        createDefaultConfig();
    }
}

void ConfigurationManager::createDefaultConfig() {
    try {
        config["learning_rate"] = "0.1";
        config["min_confidence"] = "0.3";
        config["cache_timeout"] = "300";
        config["max_history"] = "20";
        config["response_timeout"] = "5";
        config["enable_sentiment"] = "true";
        config["enable_deep_learning"] = "false";
        config["user_profiling"] = "true";
        config["train_file_pattern"] = "train*.text";
        config["max_input_length"] = "1000";
        config["backup_interval"] = "24"; // 小时
        
        saveConfig();
        
    } catch (const exception& e) {
        errorHandler.logError("ConfigurationManager", "createDefaultConfig",
                            string("创建默认配置失败: ") + e.what(), 
                            ErrorHandler::HIGH);
    }
}

void ConfigurationManager::saveConfig() {
    try {
        ofstream file(configFile);
        if (!file.is_open()) {
            throw runtime_error("无法打开配置文件进行写入");
        }
        
        file << "# AI系统配置文件" << endl;
        file << "# 学习率" << endl;
        file << "learning_rate=" << config["learning_rate"] << endl;
        file << "min_confidence=" << config["min_confidence"] << endl;
        file << "cache_timeout=" << config["cache_timeout"] << endl;
        file << "max_history=" << config["max_history"] << endl;
        file << "response_timeout=" << config["response_timeout"] << endl;
        file << "enable_sentiment=" << config["enable_sentiment"] << endl;
        file << "enable_deep_learning=" << config["enable_deep_learning"] << endl;
        file << "user_profiling=" << config["user_profiling"] << endl;
        file << "train_file_pattern=" << config["train_file_pattern"] << endl;
        file << "max_input_length=" << config["max_input_length"] << endl;
        file << "backup_interval=" << config["backup_interval"] << endl;
        
        file.close();
        
    } catch (const exception& e) {
        errorHandler.logError("ConfigurationManager", "saveConfig",
                            string("保存配置失败: ") + e.what(), 
                            ErrorHandler::HIGH);
    }
}

string ConfigurationManager::getString(const string& key, const string& defaultValue) {
    auto it = config.find(key);
    if (it != config.end()) {
        return it->second;
    }
    errorHandler.logError("ConfigurationManager", "getString",
                        "配置项不存在: " + key, ErrorHandler::LOW);
    return defaultValue;
}

int ConfigurationManager::getInt(const string& key, int defaultValue) {
    try {
        string value = getString(key);
        return value.empty() ? defaultValue : stoi(value);
    } catch (const exception& e) {
        errorHandler.logError("ConfigurationManager", "getInt",
                            string("配置项转换失败: ") + key + " - " + e.what(), 
                            ErrorHandler::MEDIUM);
        return defaultValue;
    }
}

double ConfigurationManager::getDouble(const string& key, double defaultValue) {
    try {
        string value = getString(key);
        return value.empty() ? defaultValue : stod(value);
    } catch (const exception& e) {
        errorHandler.logError("ConfigurationManager", "getDouble",
                            string("配置项转换失败: ") + key + " - " + e.what(), 
                            ErrorHandler::MEDIUM);
        return defaultValue;
    }
}

bool ConfigurationManager::getBool(const string& key, bool defaultValue) {
    string value = getString(key);
    return value.empty() ? defaultValue : (value == "true");
}

void ConfigurationManager::setValue(const string& key, const string& value) {
    try {
        config[key] = value;
        saveConfig();
    } catch (const exception& e) {
        errorHandler.logError("ConfigurationManager", "setValue",
                            string("设置配置项失败: ") + key + " - " + e.what(), 
                            ErrorHandler::MEDIUM);
    }
}

// ============================ 性能监控实现 ============================
PerformanceMonitor::PerformanceMonitor() {
    startTime = time(nullptr);
}

void PerformanceMonitor::recordOperation(const string& operation, double timeMs) {
    responseTimes[operation].push_back(timeMs);
    operationCounts[operation]++;
    
    // 保持最近100个记录
    if (responseTimes[operation].size() > 100) {
        responseTimes[operation].erase(responseTimes[operation].begin());
    }
}

void PerformanceMonitor::recordError(const string& operation) {
    errorCounts[operation]++;
}

double PerformanceMonitor::calculateAverage(const vector<double>& values) {
    if (values.empty()) return 0.0;
    double sum = 0.0;
    for (double value : values) {
        sum += value;
    }
    return sum / values.size();
}

void PerformanceMonitor::generateReport() {
    cout << "\n=== 性能报告 ===" << endl;
    cout << "运行时间: " << (time(nullptr) - startTime) << " 秒" << endl;
    
    for (const auto& entry : responseTimes) {
        double avgTime = calculateAverage(entry.second);
        double maxTime = *max_element(entry.second.begin(), entry.second.end());
        int count = operationCounts[entry.first];
        cout << entry.first << ": " << count << "次, 平均" << avgTime << "ms, 最大" << maxTime << "ms" << endl;
    }
    
    if (!errorCounts.empty()) {
        cout << "\n=== 错误统计 ===" << endl;
        for (const auto& entry : errorCounts) {
            cout << entry.first << ": " << entry.second << "次错误" << endl;
        }
    }
    
    // 内存使用估算
    cout << "\n=== 内存使用估算 ===" << endl;
    size_t totalMemory = 0;
    for (const auto& entry : responseTimes) {
        totalMemory += entry.second.size() * sizeof(double);
    }
    cout << "监控数据内存: " << totalMemory << " 字节" << endl;
}

// ============================ 用户画像实现 ============================
UserProfile::UserProfile(const string& id) : userId(id), totalInteractions(0) {}

void UserProfile::updateInterests(const string& topic) {
    topicInterests[topic]++;
    totalInteractions++;
}

void UserProfile::addPersonalInfo(const string& key, const string& value) {
    personalInfo[key] = value;
}

void UserProfile::recordConversation(const string& userInput, const string& aiResponse) {
    conversationHistory.push_back("用户: " + userInput);
    conversationHistory.push_back("AI: " + aiResponse);
    
    // 保持历史记录长度
    if (conversationHistory.size() > 100) {
        conversationHistory.erase(conversationHistory.begin(), 
                                conversationHistory.begin() + 10);
    }
}

vector<string> UserProfile::getRecommendedTopics() {
    vector<pair<string, int>> sortedTopics(topicInterests.begin(), topicInterests.end());
    sort(sortedTopics.begin(), sortedTopics.end(),
         [](const pair<string, int>& a, const pair<string, int>& b) {
             return a.second > b.second;
         });
    
    vector<string> recommendations;
    for (size_t i = 0; i < min(5, sortedTopics.size()); ++i) {
        recommendations.push_back(sortedTopics[i].first);
    }
    
    return recommendations;
}

string UserProfile::getPersonalizedGreeting() {
    if (!personalInfo["name"].empty()) {
        return "你好，" + personalInfo["name"] + "！";
    }
    return "你好！";
}

string UserProfile::getUserId() const {
    return userId;
}

int UserProfile::getTotalInteractions() const {
    return totalInteractions;
}

void UserProfile::saveToFile() {
    ofstream file("user_profile_" + userId + ".dat");
    if (!file.is_open()) return;
    
    file << "user_id=" << userId << endl;
    file << "total_interactions=" << totalInteractions << endl;
    
    for (const auto& entry : personalInfo) {
        file << "info:" << entry.first << "=" << entry.second << endl;
    }
    
    for (const auto& entry : topicInterests) {
        file << "interest:" << entry.first << "=" << entry.second << endl;
    }
    
    file.close();
}

void UserProfile::loadFromFile() {
    ifstream file("user_profile_" + userId + ".dat");
    if (!file.is_open()) return;
    
    string line;
    while (getline(file, line)) {
        vector<string> parts = TextUtils::split(line, '=');
        if (parts.size() == 2) {
            string key = TextUtils::trim(parts[0]);
            string value = TextUtils::trim(parts[1]);
            
            if (key == "total_interactions") {
                totalInteractions = stoi(value);
            } else if (key.find("info:") == 0) {
                personalInfo[key.substr(5)] = value;
            } else if (key.find("interest:") == 0) {
                topicInterests[key.substr(9)] = stoi(value);
            }
        }
    }
    file.close();
}

// ============================ 情感分析增强实现 ============================
AdvancedSentimentAnalyzer::AdvancedSentimentAnalyzer() {
    initializeSentimentLexicon();
    initializeEmotionalPatterns();
}

void AdvancedSentimentAnalyzer::initializeSentimentLexicon() {
    // 初始化情感词汇库
    sentimentLexicon = {
        {"开心", 0.8}, {"高兴", 0.7}, {"快乐", 0.8}, {"喜欢", 0.6}, {"爱", 0.9},
        {"美好", 0.7}, {"优秀", 0.6}, {"完美", 0.8}, {"棒", 0.7}, {"赞", 0.6},
        {"难过", -0.7}, {"伤心", -0.8}, {"讨厌", -0.6}, {"恨", -0.9}, {"糟糕", -0.7},
        {"差劲", -0.6}, {"生气", -0.7}, {"愤怒", -0.8}, {"失望", -0.6}, {"痛苦", -0.8}
    };
}

void AdvancedSentimentAnalyzer::initializeEmotionalPatterns() {
    emotionalPatterns["高兴"] = {"太好了", "真棒", "很开心", "很满意"};
    emotionalPatterns["生气"] = {"气死", "烦死了", "受不了", "讨厌"};
    emotionalPatterns["悲伤"] = {"难过", "伤心", "痛苦", "失望"};
    emotionalPatterns["惊讶"] = {"竟然", "居然", "没想到", "惊奇"};
}

AdvancedSentimentAnalyzer::SentimentResult AdvancedSentimentAnalyzer::analyzeDetailed(const string& text) {
    SentimentResult result;
    vector<string> tokens = TextUtils::tokenize(text);
    
    double totalScore = 0.0;
    int emotionWordCount = 0;
    
    for (const string& token : tokens) {
        if (sentimentLexicon.find(token) != sentimentLexicon.end()) {
            double wordScore = sentimentLexicon[token];
            totalScore += wordScore;
            emotionWordCount++;
            
            if (abs(wordScore) > 0.5) {
                result.keyEmotionalWords.push_back(token);
            }
        }
    }
    
    result.score = emotionWordCount > 0 ? totalScore / emotionWordCount : 0.0;
    result.emotion = classifyEmotion(result.score, result.keyEmotionalWords, text);
    result.confidence = calculateConfidence(emotionWordCount, tokens.size());
    
    return result;
}

string AdvancedSentimentAnalyzer::classifyEmotion(double score, const vector<string>& keyWords, const string& text) {
    // 检查情感模式
    for (const auto& pattern : emotionalPatterns) {
        for (const string& phrase : pattern.second) {
            if (TextUtils::contains(text, phrase)) {
                return pattern.first;
            }
        }
    }
    
    // 基于分数分类
    if (score > 0.7) return "兴奋";
    if (score > 0.3) return "高兴";
    if (score > -0.3) return "平静";
    if (score > -0.7) return "悲伤";
    return "愤怒";
}

double AdvancedSentimentAnalyzer::calculateConfidence(int emotionWordCount, int totalWordCount) {
    if (totalWordCount == 0) return 0.0;
    double ratio = static_cast<double>(emotionWordCount) / totalWordCount;
    return min(1.0, ratio * 3.0); // 置信度计算
}

// ============================ 强化学习实现 ============================
ReinforcementLearner::ReinforcementLearner(double lr, double df, double er, double ed)
    : learningRate(lr), discountFactor(df), explorationRate(er), explorationDecay(ed) {}

string ReinforcementLearner::selectBestAction(const string& state, const vector<string>& possibleActions) {
    // 探索：随机选择动作
    if ((rand() % 100) / 100.0 < explorationRate) {
        return possibleActions[rand() % possibleActions.size()];
    }
    
    // 利用：选择最佳动作
    string bestAction = possibleActions[0];
    double bestValue = -1000.0;
    
    for (const string& action : possibleActions) {
        double value = qTable[state][action];
        if (value > bestValue) {
            bestValue = value;
            bestAction = action;
        }
    }
    
    return bestAction;
}

void ReinforcementLearner::updateQValue(const string& state, const string& action, 
                   double reward, const string& nextState, const vector<string>& nextActions) {
    double currentQ = qTable[state][action];
    double maxNextQ = 0.0;
    
    // 找到下一个状态的最大Q值
    for (const string& nextAction : nextActions) {
        maxNextQ = max(maxNextQ, qTable[nextState][nextAction]);
    }
    
    // Q学习更新公式
    qTable[state][action] = currentQ + learningRate * 
                           (reward + discountFactor * maxNextQ - currentQ);
    
    // 衰减探索率
    explorationRate *= explorationDecay;
}

double ReinforcementLearner::getReward(const string& userResponse, const string& aiAction) {
    // 简单的奖励函数
    if (userResponse.find("谢谢") != string::npos || 
        userResponse.find("很好") != string::npos ||
        userResponse.find("正确") != string::npos) {
        return 1.0; // 正面奖励
    } else if (userResponse.find("不对") != string::npos ||
              userResponse.find("错误") != string::npos ||
              userResponse.find("不好") != string::npos) {
        return -1.0; // 负面奖励
    }
    return 0.0; // 中性奖励
}

void ReinforcementLearner::saveQTable() {
    ofstream file("qtable.dat");
    if (!file.is_open()) return;
    
    for (const auto& stateEntry : qTable) {
        for (const auto& actionEntry : stateEntry.second) {
            file << stateEntry.first << "|" << actionEntry.first << "|" << actionEntry.second << endl;
        }
    }
    file.close();
}

void ReinforcementLearner::loadQTable() {
    ifstream file("qtable.dat");
    if (!file.is_open()) return;
    
    string line;
    while (getline(file, line)) {
        vector<string> parts = TextUtils::split(line, '|');
        if (parts.size() == 3) {
            qTable[parts[0]][parts[1]] = stod(parts[2]);
        }
    }
    file.close();
}




// ============================ 高级文本处理实现 ============================
AdvancedTextProcessor::AdvancedTextProcessor() {
    initializeSynonyms();
    initializeWordWeights();
}

void AdvancedTextProcessor::initializeSynonyms() {
    // 手动构建同义词表
    vector<string> synonymPairs = {
        "高兴-开心", "难过-悲伤", "快速-迅速", "美丽-漂亮",
        "电脑-计算机", "手机-电话", "汽车-轿车", "食物-食品",
        "学习-研究", "帮助-协助", "问题-疑问", "回答-回复"
    };
    
    for (const string& pair : synonymPairs) {
        synonyms.insert(pair);
    }
}

void AdvancedTextProcessor::initializeWordWeights() {
    // 基于词性的重要性权重
    wordImportance = {
        {"什么", 3}, {"如何", 3}, {"为什么", 4}, {"怎样", 3},
        {"解释", 4}, {"定义", 4}, {"示例", 3}, {"区别", 4},
        {"我", 1}, {"你", 1}, {"他", 1}, {"这", 1}, {"那", 1}
    };
}

vector<string> AdvancedTextProcessor::intelligentTokenize(const string& text) {
    vector<string> tokens = TextUtils::tokenize(text);
    vector<string> enhancedTokens;
    
    for (const string& token : tokens) {
        // 检查同义词
        string enhancedToken = expandSynonyms(token);
        enhancedTokens.push_back(enhancedToken);
        
        // 如果是重要词，添加权重标记
        if (wordImportance.find(token) != wordImportance.end()) {
            enhancedTokens.push_back("IMPORTANT_" + token);
        }
    }
    
    return enhancedTokens;
}

string AdvancedTextProcessor::expandSynonyms(const string& word) {
    for (const string& pair : synonyms) {
        size_t pos = pair.find('-');
        if (pos != string::npos) {
            string word1 = pair.substr(0, pos);
            string word2 = pair.substr(pos + 1);
            
            if (word == word1) return word2;
            if (word == word2) return word1;
        }
    }
    return word;
}

// ============================ 增强语义分析实现 ============================
EnhancedSemanticAnalyzer::EnhancedSemanticAnalyzer() {
    initializeSemanticGroups();
}

void EnhancedSemanticAnalyzer::initializeSemanticGroups() {
    semanticGroups["时间"] = {"今天", "明天", "昨天", "现在", "将来", "过去"};
    semanticGroups["天气"] = {"天气", "气温", "下雨", "下雪", "晴天", "阴天"};
    semanticGroups["学习"] = {"学习", "教育", "学校", "老师", "学生", "课程"};
    semanticGroups["技术"] = {"编程", "代码", "计算机", "软件", "硬件", "网络"};
    semanticGroups["情感"] = {"高兴", "开心", "难过", "生气", "喜欢", "讨厌"};
}

double EnhancedSemanticAnalyzer::enhancedSimilarity(const string& text1, const string& text2) {
    vector<string> tokens1 = TextUtils::tokenize(text1);
    vector<string> tokens2 = TextUtils::tokenize(text2);
    
    double baseSimilarity = calculateBaseSimilarity(tokens1, tokens2);
    double semanticSimilarity = calculateSemanticSimilarity(tokens1, tokens2);
    double structuralSimilarity = calculateStructuralSimilarity(text1, text2);
    
    return 0.4 * baseSimilarity + 0.4 * semanticSimilarity + 0.2 * structuralSimilarity;
}

double EnhancedSemanticAnalyzer::calculateBaseSimilarity(const vector<string>& tokens1, const vector<string>& tokens2) {
    set<string> set1(tokens1.begin(), tokens1.end());
    set<string> set2(tokens2.begin(), tokens2.end());
    
    set<string> intersection, union_set;
    set_intersection(set1.begin(), set1.end(), set2.begin(), set2.end(),
                    inserter(intersection, intersection.begin()));
    set_union(set1.begin(), set1.end(), set2.begin(), set2.end(),
             inserter(union_set, union_set.begin()));
    
    return union_set.empty() ? 0.0 : 
           static_cast<double>(intersection.size()) / union_set.size();
}

double EnhancedSemanticAnalyzer::calculateSemanticSimilarity(const vector<string>& tokens1, const vector<string>& tokens2) {
    double score = 0.0;
    int matches = 0;
    
    for (const string& token1 : tokens1) {
        for (const string& token2 : tokens2) {
            if (areSemanticallyRelated(token1, token2)) {
                score += 1.0;
                matches++;
            }
        }
    }
    
    return matches > 0 ? score / (tokens1.size() + tokens2.size()) : 0.0;
}

bool EnhancedSemanticAnalyzer::areSemanticallyRelated(const string& word1, const string& word2) {
    for (const auto& group : semanticGroups) {
        bool found1 = false, found2 = false;
        for (const string& word : group.second) {
            if (word == word1) found1 = true;
            if (word == word2) found2 = true;
        }
        if (found1 && found2) return true;
    }
    return false;
}

double EnhancedSemanticAnalyzer::calculateStructuralSimilarity(const string& text1, const string& text2) {
    // 基于句子结构的相似度
    double lengthRatio = min(text1.length(), text2.length()) / 
                       (double)max(text1.length(), text2.length());
    
    // 问句检测
    bool isQuestion1 = text1.find("?") != string::npos || 
                      text1.find("什么") != string::npos ||
                      text1.find("如何") != string::npos;
    bool isQuestion2 = text2.find("?") != string::npos || 
                      text2.find("什么") != string::npos ||
                      text2.find("如何") != string::npos;
    
    double questionBonus = (isQuestion1 == isQuestion2) ? 0.1 : 0.0;
    
    return lengthRatio * 0.8 + questionBonus;
}

// ============================ 智能回答生成器实现 ============================
SmartResponseGenerator::SmartResponseGenerator() {
    initializeTemplates();
    initializePatterns();
}

void SmartResponseGenerator::initializeTemplates() {
    responseTemplates["问候"] = {
        "你好！{时间问候}有什么可以帮你的？",
        "嗨！{个性化问候}今天想聊什么？",
        "你好啊！{用户状态}我很乐意帮助你。"
    };
    
    responseTemplates["询问"] = {
        "关于{主题}，我了解到：{知识}",
        "{主题}是一个很有趣的话题，{详细信息}",
        "根据我的知识，{主题}{解释}"
    };
    
    responseTemplates["感谢"] = {
        "不用客气！{热情回应}",
        "很高兴能帮到你！{后续建议}",
        "这是我的荣幸！{鼓励话语}"
    };
    
    responseTemplates["情感"] = {
        "听起来你很{情感}！{情感回应}",
        "我理解你感到{情感}。{支持话语}",
        "{情感}的时候，{建议话语}"
    };
}

void SmartResponseGenerator::initializePatterns() {
    questionPatterns["什么"] = "定义类问题";
    questionPatterns["如何"] = "方法类问题"; 
    questionPatterns["为什么"] = "原因类问题";
    questionPatterns["怎样"] = "过程类问题";
    questionPatterns["区别"] = "比较类问题";
}

string SmartResponseGenerator::generateSmartResponse(const string& input, const string& knowledge, 
                            const UserProfile& profile, const string& emotion) {
    string questionType = detectQuestionType(input);
    string template = selectTemplate(questionType, input, emotion);
    
    return fillTemplate(template, input, knowledge, profile, emotion);
}

string SmartResponseGenerator::detectQuestionType(const string& input) {
    for (const auto& pattern : questionPatterns) {
        if (input.find(pattern.first) != string::npos) {
            return pattern.second;
        }
    }
    return "一般问题";
}

string SmartResponseGenerator::selectTemplate(const string& questionType, const string& input, const string& emotion) {
    if (!emotion.empty() && responseTemplates.find("情感") != responseTemplates.end()) {
        const vector<string>& templates = responseTemplates["情感"];
        return templates[rand() % templates.size()];
    }
    
    if (responseTemplates.find(questionType) != responseTemplates.end()) {
        const vector<string>& templates = responseTemplates[questionType];
        return templates[rand() % templates.size()];
    }
    
    return "这很有趣，能告诉我更多吗？";
}

string SmartResponseGenerator::fillTemplate(const string& template, const string& input, 
                       const string& knowledge, const UserProfile& profile, const string& emotion) {
    string result = template;
    
    // 替换变量
    TextUtils::replace(result, "{时间问候}", getTimeGreeting());
    TextUtils::replace(result, "{个性化问候}", profile.getPersonalizedGreeting());
    TextUtils::replace(result, "{用户状态}", getUserStatus(profile));
    TextUtils::replace(result, "{主题}", extractTopic(input));
    TextUtils::replace(result, "{知识}", knowledge);
    TextUtils::replace(result, "{详细信息}", enhanceKnowledge(knowledge));
    TextUtils::replace(result, "{解释}", generateExplanation(knowledge));
    TextUtils::replace(result, "{热情回应}", getEnthusiasticResponse());
    TextUtils::replace(result, "{后续建议}", getFollowupSuggestion(input));
    TextUtils::replace(result, "{鼓励话语}", getEncouragingWords());
    TextUtils::replace(result, "{情感}", emotion);
    TextUtils::replace(result, "{情感回应}", getEmotionalResponse(emotion));
    TextUtils::replace(result, "{支持话语}", getSupportWords(emotion));
    TextUtils::replace(result, "{建议话语}", getAdviceWords(emotion));
    
    return result;
}

string SmartResponseGenerator::getTimeGreeting() {
    time_t now = time(nullptr);
    tm* local = localtime(&now);
    int hour = local->tm_hour;
    
    if (hour < 12) return "早上好";
    else if (hour < 18) return "下午好";
    else return "晚上好";
}

string SmartResponseGenerator::getUserStatus(const UserProfile& profile) {
    int interactions = profile.getTotalInteractions();
    if (interactions < 10) return "欢迎新朋友";
    else if (interactions < 50) return "老朋友";
    else return "忠实用户";
}

string SmartResponseGenerator::extractTopic(const string& input) {
    vector<string> tokens = TextUtils::tokenize(input);
    if (tokens.size() > 1) {
        return tokens[0] + tokens[1]; // 简单提取前两个词作为主题
    }
    return input;
}

string SmartResponseGenerator::enhanceKnowledge(const string& knowledge) {
    if (knowledge.empty()) return "这是一个很有意思的话题";
    return "让我详细解释一下：" + knowledge;
}

string SmartResponseGenerator::generateExplanation(const string& knowledge) {
    if (knowledge.length() > 50) {
        return "涉及多个方面，包括" + knowledge.substr(0, 30) + "...";
    }
    return knowledge;
}

string SmartResponseGenerator::getEnthusiasticResponse() {
    vector<string> responses = {"随时为你服务", "很高兴能帮助你", "期待继续交流"};
    return responses[rand() % responses.size()];
}

string SmartResponseGenerator::getFollowupSuggestion(const string& input) {
    if (input.find("什么") != string::npos) {
        return "如果你有其他问题，尽管问我";
    } else if (input.find("如何") != string::npos) {
        return "需要更详细的步骤说明吗？";
    }
    return "还有什么想了解的吗？";
}

string SmartResponseGenerator::getEncouragingWords() {
    vector<string> words = {"继续努力", "保持好奇心", "学习使人进步"};
    return words[rand() % words.size()];
}

string SmartResponseGenerator::getEmotionalResponse(const string& emotion) {
    if (emotion == "高兴" || emotion == "兴奋") {
        return "正能量总是让人愉悦";
    } else if (emotion == "悲伤" || emotion == "愤怒") {
        return "有时候倾诉会让心情好一些";
    }
    return "情绪是生活的一部分";
}

string SmartResponseGenerator::getSupportWords(const string& emotion) {
    if (emotion == "悲伤") {
        return "如果你需要倾诉，我在这里";
    } else if (emotion == "愤怒") {
        return "冷静一下，深呼吸";
    }
    return "我理解你的感受";
}

string SmartResponseGenerator::getAdviceWords(const string& emotion) {
    if (emotion == "高兴") {
        return "享受这份美好时光";
    } else if (emotion == "悲伤") {
        return "做些喜欢的事情转移注意力";
    }
    return "保持积极心态很重要";
}

// ============================ 高级上下文管理实现 ============================
AdvancedContextManager::AdvancedContextManager() {
    context.conversationDepth = 0;
}

void AdvancedContextManager::updateContext(const string& userInput, const string& aiResponse) {
    // 保存当前上下文
    contextHistory.push(context);
    
    // 更新话题
    context.currentTopic = detectTopic(userInput);
    
    // 更新意图
    context.lastUserIntent = detectIntent(userInput);
    context.lastAIIntent = detectIntent(aiResponse);
    
    // 更新对话深度
    context.conversationDepth++;
    
    // 记录问题
    if (isQuestion(userInput)) {
        context.recentQuestions.push_back(userInput);
        if (context.recentQuestions.size() > 5) {
            context.recentQuestions.erase(context.recentQuestions.begin());
        }
    }
}

string AdvancedContextManager::getContextualResponse(const string& input, const string& baseResponse) {
    // 基于上下文调整回应
    if (context.conversationDepth > 3 && isSimilarToRecentQuestion(input)) {
        return "我们刚才讨论过相关话题。" + baseResponse;
    }
    
    if (context.lastUserIntent == "询问" && context.lastAIIntent == "解释") {
        return "继续刚才的话题，" + baseResponse;
    }
    
    return baseResponse;
}

bool AdvancedContextManager::isSimilarToRecentQuestion(const string& input) {
    EnhancedSemanticAnalyzer analyzer;
    for (const string& question : context.recentQuestions) {
        if (analyzer.enhancedSimilarity(input, question) > 0.7) {
            return true;
        }
    }
    return false;
}

string AdvancedContextManager::detectTopic(const string& input) {
    vector<string> tokens = TextUtils::tokenize(input);
    set<string> topics = {"天气", "时间", "新闻", "体育", "科技", "音乐", "电影", "食物"};
    
    for (const string& token : tokens) {
        if (topics.find(token) != topics.end()) {
            return token;
        }
    }
    
    return "其他";
}

string AdvancedContextManager::detectIntent(const string& text) {
    if (text.find("?") != string::npos || 
        text.find("什么") != string::npos ||
        text.find("如何") != string::npos) {
        return "询问";
    } else if (text.find("谢谢") != string::npos) {
        return "感谢";
    } else if (isGreeting(text)) {
        return "问候";
    }
    return "陈述";
}

bool AdvancedContextManager::isQuestion(const string& text) {
    return text.find("?") != string::npos || 
           text.find("什么") != string::npos ||
           text.find("如何") != string::npos ||
           text.find("为什么") != string::npos;
}

bool AdvancedContextManager::isGreeting(const string& text) {
    return text.find("你好") != string::npos ||
           text.find("嗨") != string::npos ||
           text.find("早上好") != string::npos ||
           text.find("晚上好") != string::npos;
}

void AdvancedContextManager::revertContext() {
    if (!contextHistory.empty()) {
        context = contextHistory.top();
        contextHistory.pop();
    }
}

string AdvancedContextManager::getCurrentTopic() const {
    return context.currentTopic;
}

int AdvancedContextManager::getConversationDepth() const {
    return context.conversationDepth;
}

// ============================ 智能缓存系统实现 ============================
IntelligentCache::IntelligentCache(int size, double threshold) 
    : maxSize(size), similarityThreshold(threshold) {}

string IntelligentCache::getIntelligentResponse(const string& query) {
    // 精确匹配
    auto exactMatch = cache.find(query);
    if (exactMatch != cache.end()) {
        exactMatch->second.accessCount++;
        return exactMatch->second.response;
    }
    
    // 语义匹配
    EnhancedSemanticAnalyzer analyzer;
    for (const auto& entry : cache) {
        if (analyzer.enhancedSimilarity(query, entry.first) > similarityThreshold) {
            entry.second.accessCount++;
            return entry.second.response;
        }
    }
    
    return "";
}

void IntelligentCache::cacheResponse(const string& query, const string& response, double confidence) {
    // 如果缓存已满，移除最不常用的
    if (cache.size() >= maxSize) {
        removeLeastUsed();
    }
    
    CacheEntry entry{response, time(nullptr), 1, confidence};
    cache[query] = entry;
}

void IntelligentCache::removeLeastUsed() {
    string leastUsedKey;
    int minAccessCount = INT_MAX;
    
    for (const auto& entry : cache) {
        if (entry.second.accessCount < minAccessCount) {
            minAccessCount = entry.second.accessCount;
            leastUsedKey = entry.first;
        }
    }
    
    if (!leastUsedKey.empty()) {
        cache.erase(leastUsedKey);
    }
}

void IntelligentCache::cleanup() {
    time_t currentTime = time(nullptr);
    for (auto it = cache.begin(); it != cache.end(); ) {
        // 移除过期或低置信度的缓存
        if (currentTime - it->second.timestamp > 3600 || // 1小时
            it->second.confidence < 0.3) {
            it = cache.erase(it);
        } else {
            ++it;
        }
    }
}

int IntelligentCache::getSize() const {
    return cache.size();
}

// ============================ 文件格式支持扩展实现 ============================
vector<string> MultiFormatReader::readDocument(const string& filepath) {
    string extension = fs::path(filepath).extension().string();
    
    if (extension == ".txt" || extension == ".text") {
        return readTextFile(filepath);
    } else if (extension == ".csv") {
        return readCSVFile(filepath);
    } else if (extension == ".md") {
        return readMarkdownFile(filepath);
    }
    
    return vector<string>();
}

vector<string> MultiFormatReader::readTextFile(const string& filepath) {
    vector<string> lines;
    ifstream file(filepath);
    string line;
    
    while (getline(file, line)) {
        line = TextUtils::trim(line);
        if (!line.empty()) {
            lines.push_back(line);
        }
    }
    file.close();
    return lines;
}

vector<string> MultiFormatReader::readCSVFile(const string& filepath) {
    vector<string> content;
    ifstream file(filepath);
    string line;
    
    while (getline(file, line)) {
        line = TextUtils::trim(line);
        if (line.empty() || line[0] == '#') continue;
        
        vector<string> fields = TextUtils::split(line, ',');
        for (const string& field : fields) {
            if (!field.empty()) {
                content.push_back(field);
            }
        }
    }
    file.close();
    return content;
}

vector<string> MultiFormatReader::readMarkdownFile(const string& filepath) {
    vector<string> content;
    ifstream file(filepath);
    string line;
    
    while (getline(file, line)) {
        line = TextUtils::trim(line);
        if (line.empty() || line[0] == '#') continue;
        
        // 移除Markdown标记
        line = regex_replace(line, regex("#+\\s*"), "");
        line = regex_replace(line, regex("\\*\\*|__"), "");
        line = regex_replace(line, regex("\\*|_"), "");
        
        if (!line.empty()) {
            content.push_back(line);
        }
    }
    file.close();
    return content;
}

// ============================ 知识库管理实现 ============================
bool KnowledgeBase::loadFromFolder(const string& folderPath) {
    if (!fs::exists(folderPath)) {
        return false;
    }
    
    int loadedCount = 0;
    for (const auto& entry : fs::directory_iterator(folderPath)) {
        if (entry.is_regular_file()) {
            string filename = entry.path().filename().string();
            if (loadDocument(entry.path().string(), filename)) {
                loadedCount++;
            }
        }
    }
    
    return loadedCount > 0;
}

bool KnowledgeBase::loadDocument(const string& filepath, const string& docName) {
    vector<string> content = formatReader.readDocument(filepath);
    if (content.empty()) {
        return false;
    }
    
    documentContent[docName] = TextUtils::join(content, "\n");
    indexDocument(content, docName);
    
    return true;
}

void KnowledgeBase::indexDocument(const vector<string>& content, const string& docName) {
    for (const string& line : content) {
        vector<string> sentences = splitIntoSentences(line);
        
        for (const string& sentence : sentences) {
            vector<string> keywords = extractKeywords(sentence);
            for (const string& keyword : keywords) {
                knowledgeData[keyword].push_back(sentence);
            }
        }
    }
}

vector<string> KnowledgeBase::splitIntoSentences(const string& text) {
    vector<string> sentences;
    stringstream ss(text);
    string sentence;
    
    while (getline(ss, sentence, '.')) {
        sentence = TextUtils::trim(sentence);
        if (!sentence.empty() && sentence.length() > 5) {
            sentences.push_back(sentence);
        }
    }
    
    return sentences;
}

vector<string> KnowledgeBase::extractKeywords(const string& sentence) {
    vector<string> tokens = TextUtils::tokenize(sentence);
    vector<string> keywords;
    
    set<string> stopWords = {"the", "a", "an", "and", "or", "but", "in", "on", "at", 
                            "to", "for", "of", "with", "by", "is", "are", "was", "were"};
    
    for (const string& token : tokens) {
        if (token.length() > 2 && stopWords.find(token) == stopWords.end()) {
            keywords.push_back(token);
        }
    }
    
    return keywords;
}

string KnowledgeBase::searchKnowledge(const string& query) {
    vector<string> tokens = TextUtils::tokenize(query);
    vector<string> results;
    
    for (const string& token : tokens) {
        if (knowledgeData.find(token) != knowledgeData.end()) {
            const vector<string>& sentences = knowledgeData[token];
            if (!sentences.empty()) {
                results.insert(results.end(), sentences.begin(), sentences.end());
            }
        }
    }
    
    if (!results.empty()) {
        // 返回前3个结果
        int count = min(3, (int)results.size());
        return TextUtils::join(vector<string>(results.begin(), results.begin() + count), " ");
    }
    
    return "";
}

map<string, int> KnowledgeBase::getStats() {
    map<string, int> stats;
    stats["documents"] = documentContent.size();
    stats["keywords"] = knowledgeData.size();
    
    int totalSentences = 0;
    for (const auto& entry : knowledgeData) {
        totalSentences += entry.second.size();
    }
    stats["sentences"] = totalSentences;
    
    return stats;
}





// ============================ EnhancedDialogueAI类实现 ============================
EnhancedDialogueAI::EnhancedDialogueAI() : systemMode(false), smartCache(1000, 0.8), 
                          config(errorHandler), lastBackupTime(time(nullptr)) {
    try {
        initializeStopWords();
        loadKnowledge();
        rlLearner.loadQTable();
        userProfile.loadFromFile();
        
        // 记录初始内存使用
        memoryMonitor.recordComponentMemory("KnowledgeBase", 
            knowledgeBase.size() * sizeof(pair<string, vector<string>>));
        memoryMonitor.recordComponentMemory("WordFrequency", 
            wordFrequency.size() * sizeof(pair<string, int>));
        
        cout << "AI系统初始化完成" << endl;
        cout << "知识库条目: " << knowledgeBase.size() << endl;
        cout << "词汇表大小: " << wordFrequency.size() << endl;
        
    } catch (const exception& e) {
        errorHandler.logError("EnhancedDialogueAI", "Constructor",
                            string("初始化失败: ") + e.what(), 
                            ErrorHandler::CRITICAL);
    }
}

void EnhancedDialogueAI::initializeStopWords() {
    try {
        vector<string> stops = {
            "the", "a", "an", "and", "or", "but", "in", "on", "at", "to", "for", 
            "of", "with", "by", "is", "are", "was", "were", "be", "been", "being",
            "have", "has", "had", "do", "does", "did", "will", "would", "could",
            "should", "may", "might", "can", "what", "where", "when", "why", "how",
            "i", "you", "he", "she", "it", "we", "they", "me", "him", "her", "us", "them"
        };
        stopWords.insert(stops.begin(), stops.end());
        
    } catch (const exception& e) {
        errorHandler.logError("EnhancedDialogueAI", "initializeStopWords",
                            string("初始化停用词失败: ") + e.what(), 
                            ErrorHandler::HIGH);
    }
}

bool EnhancedDialogueAI::checkCloseCommand(const string& input) {
    string lowerInput = TextUtils::toLower(TextUtils::trim(input));
    if (lowerInput == "close") {
        // 保存所有数据
        saveKnowledge();
        userProfile.saveToFile();
        rlLearner.saveQTable();
        // 创建关闭前的备份
        backupSystem.createBackup("system_shutdown");
        cout << "数据已保存，程序关闭。" << endl;
        return true;
    } else if (lowerInput == "closed") {
        cout << "退出当前菜单。" << endl;
        return true;
    }
    return false;
}

void EnhancedDialogueAI::checkAutoBackup() {
    time_t currentTime = time(nullptr);
    int backupInterval = config.getInt("backup_interval", 24) * 3600; // 转换为秒
    
    if (currentTime - lastBackupTime >= backupInterval) {
        cout << "执行自动备份..." << endl;
        if (backupSystem.createBackup("auto_backup")) {
            lastBackupTime = currentTime;
        }
    }
}

string EnhancedDialogueAI::getValidatedInput(const string& prompt) {
    while (true) {
        if (!prompt.empty()) {
            cout << prompt;
        }
        
        string input;
        getline(cin, input);
        
        // 检查关闭命令
        if (checkCloseCommand(input)) {
            return input;
        }
        
        // 输入验证
        InputValidator::ValidationResult result = inputValidator.validateInput(
            input, config.getInt("max_input_length", 1000));
        
        if (result.isValid) {
            return result.sanitizedInput;
        } else {
            cout << "输入错误: " << result.errorMessage << endl;
            cout << "请重新输入: ";
        }
    }
}

bool EnhancedDialogueAI::learnFromMultipleFiles(const string& filePattern) {
    auto start = chrono::high_resolution_clock::now();
    
    try {
        // 查找匹配的文件
        vector<string> trainFiles;
        string pattern = filePattern;
        
        // 将通配符转换为正则表达式
        string regexPattern = pattern;
        regexPattern = regex_replace(regexPattern, regex("\\."), "\\.");
        regexPattern = regex_replace(regexPattern, regex("\\*"), ".*");
        regexPattern = regex_replace(regexPattern, regex("\\?"), ".");
        
        regex fileRegex(regexPattern, regex::icase);
        
        // 遍历当前目录
        for (const auto& entry : fs::directory_iterator(".")) {
            if (entry.is_regular_file()) {
                string filename = entry.path().filename().string();
                if (regex_match(filename, fileRegex)) {
                    trainFiles.push_back(filename);
                }
            }
        }
        
        if (trainFiles.empty()) {
            errorHandler.logError("EnhancedDialogueAI", "learnFromMultipleFiles",
                                "没有找到训练文件: " + filePattern, 
                                ErrorHandler::MEDIUM);
            perfMonitor.recordError("learnFromMultipleFiles");
            return false;
        }
        
        // 按文件名排序
        sort(trainFiles.begin(), trainFiles.end());
        
        cout << "找到 " << trainFiles.size() << " 个训练文件:" << endl;
        for (const string& file : trainFiles) {
            cout << "  - " << file << endl;
        }
        cout << "开始学习..." << endl;
        
        // 逐个学习文件
        int learnedCount = 0;
        for (const string& filename : trainFiles) {
            if (learnFromSingleFile(filename)) {
                learnedCount++;
                cout << "成功学习文件: " << filename << endl;
            } else {
                errorHandler.logError("EnhancedDialogueAI", "learnFromMultipleFiles",
                                    "学习文件失败: " + filename, 
                                    ErrorHandler::MEDIUM);
            }
        }
        
        // 保存学习结果
        saveKnowledge();
        
        auto end = chrono::high_resolution_clock::now();
        chrono::duration<double, milli> duration = end - start;
        perfMonitor.recordOperation("learnFromMultipleFiles", duration.count());
        
        cout << "学习完成！成功学习 " << learnedCount << " 个文件。" << endl;
        
        // 学习完成后创建备份
        backupSystem.createBackup("after_training");
        
        return learnedCount > 0;
        
    } catch (const exception& e) {
        errorHandler.logError("EnhancedDialogueAI", "learnFromMultipleFiles",
                            string("学习过程失败: ") + e.what(), 
                            ErrorHandler::HIGH);
        return false;
    }
}

bool EnhancedDialogueAI::learnFromSingleFile(const string& filename) {
    try {
        ifstream file(filename);
        if (!file.is_open()) {
            errorHandler.logError("EnhancedDialogueAI", "learnFromSingleFile",
                                "无法打开文件: " + filename, 
                                ErrorHandler::MEDIUM);
            return false;
        }
        
        vector<string> dialogueLines;
        string line;
        while (getline(file, line)) {
            line = TextUtils::trim(line);
            if (!line.empty()) {
                dialogueLines.push_back(line);
            }
        }
        file.close();
        
        // 分析对话对
        for (size_t i = 0; i + 1 < dialogueLines.size(); i += 2) {
            string question = dialogueLines[i];
            string answer = dialogueLines[i + 1];
            learnFromPair(question, answer);
        }
        
        return true;
        
    } catch (const exception& e) {
        errorHandler.logError("EnhancedDialogueAI", "learnFromSingleFile",
                            string("学习文件失败: ") + filename + " - " + e.what(), 
                            ErrorHandler::MEDIUM);
        return false;
    }
}

void EnhancedDialogueAI::learnFromPair(const string& question, const string& answer) {
    try {
        vector<string> qTokens = textProcessor.intelligentTokenize(question);
        string trigger = extractTrigger(qTokens);
        
        if (!trigger.empty()) {
            vector<string>& responses = knowledgeBase[trigger];
            bool exists = false;
            for (const string& resp : responses) {
                if (resp == answer) {
                    exists = true;
                    break;
                }
            }
            
            if (!exists) {
                responses.push_back(answer);
            }
        }
        
        // 更新词频
        for (const string& token : qTokens) {
            if (stopWords.find(token) == stopWords.end()) {
                wordFrequency[token]++;
            }
        }
        
        // 更新用户画像
        userProfile.updateInterests(extractTopic(question));
        
    } catch (const exception& e) {
        errorHandler.logError("EnhancedDialogueAI", "learnFromPair",
                            string("学习对话对失败: ") + e.what(), 
                            ErrorHandler::MEDIUM);
    }
}

string EnhancedDialogueAI::extractTrigger(const vector<string>& tokens) {
    if (tokens.empty()) return "";
    
    string bestWord;
    int maxFreq = -1;
    
    for (const string& token : tokens) {
        if (stopWords.find(token) != stopWords.end()) continue;
        
        if (wordFrequency[token] > maxFreq) {
            maxFreq = wordFrequency[token];
            bestWord = token;
        }
    }
    
    if (bestWord.empty()) {
        for (const string& token : tokens) {
            if (stopWords.find(token) == stopWords.end()) {
                return token;
            }
        }
    }
    
    return bestWord;
}

string EnhancedDialogueAI::extractTopic(const string& text) {
    vector<string> tokens = TextUtils::tokenize(text);
    set<string> topics = {"天气", "时间", "新闻", "体育", "科技", "音乐", "电影", "食物", 
                         "编程", "学习", "工作", "旅行", "健康", "游戏"};
    
    for (const string& token : tokens) {
        if (topics.find(token) != topics.end()) {
            return token;
        }
    }
    
    return "其他";
}

string EnhancedDialogueAI::generateEnhancedResponse(const string& input) {
    auto start = chrono::high_resolution_clock::now();
    
    try {
        // 1. 智能缓存检查
        string cached = smartCache.getIntelligentResponse(input);
        if (!cached.empty()) {
            auto end = chrono::high_resolution_clock::now();
            chrono::duration<double, milli> duration = end - start;
            perfMonitor.recordOperation("generateResponse_cached", duration.count());
            return cached;
        }
        
        string response;
        
        // 2. 情感分析
        if (config.getBool("enable_sentiment", true)) {
            auto sentimentResult = sentimentAnalyzer.analyzeDetailed(input);
            if (sentimentResult.confidence > 0.5) {
                // 根据情感调整回应
                response = generateEmotionalResponse(input, sentimentResult);
            }
        }
        
        // 3. 首先尝试从知识库获取信息
        if (response.empty()) {
            string kbResponse = kb.searchKnowledge(input);
            if (!kbResponse.empty()) {
                response = responseGenerator.generateSmartResponse(input, kbResponse, userProfile);
            }
        }
        
        // 4. 如果没有知识库信息，使用学习到的模式
        if (response.empty()) {
            vector<string> tokens = textProcessor.intelligentTokenize(input);
            string trigger = extractTrigger(tokens);
            
            if (!trigger.empty() && knowledgeBase.find(trigger) != knowledgeBase.end()) {
                const vector<string>& responses = knowledgeBase[trigger];
                if (!responses.empty()) {
                    response = responses[rand() % responses.size()];
                }
            }
        }
        
        // 5. 使用强化学习选择最佳回应
        if (response.empty()) {
            vector<string> possibleActions = getDefaultResponses();
            string state = getStateRepresentation(input);
            response = rlLearner.selectBestAction(state, possibleActions);
        }
        
        // 6. 默认回答
        if (response.empty()) {
            response = getDefaultResponse();
        }
        
        // 7. 上下文感知调整
        response = contextManager.getContextualResponse(input, response);
        
        // 8. 更新上下文
        contextManager.updateContext(input, response);
        
        // 9. 更新用户画像
        userProfile.recordConversation(input, response);
        userProfile.updateInterests(extractTopic(input));
        
        // 10. 缓存结果
        double confidence = calculateConfidence(input, response);
        smartCache.cacheResponse(input, response, confidence);
        
        auto end = chrono::high_resolution_clock::now();
        chrono::duration<double, milli> duration = end - start;
        perfMonitor.recordOperation("generateEnhancedResponse", duration.count());
        
        return response;
        
    } catch (const exception& e) {
        errorHandler.logError("EnhancedDialogueAI", "generateEnhancedResponse",
                            string("生成回应失败: ") + e.what(), 
                            ErrorHandler::HIGH);
        return "抱歉，我遇到了一些问题，请稍后再试。";
    }
}

string EnhancedDialogueAI::generateEmotionalResponse(const string& input, const AdvancedSentimentAnalyzer::SentimentResult& sentiment) {
    string kbResponse = kb.searchKnowledge(input);
    return responseGenerator.generateSmartResponse(input, kbResponse, userProfile, sentiment.emotion);
}

string EnhancedDialogueAI::getStateRepresentation(const string& input) {
    // 将输入和上下文转换为状态表示
    string topic = contextManager.getCurrentTopic();
    return input + "|" + topic + "|" + to_string(userProfile.getTotalInteractions());
}

vector<string> EnhancedDialogueAI::getDefaultResponses() {
    return {
        "我不太明白，请再说详细一些。",
        "这很有趣，能告诉我更多吗？",
        "我需要学习更多关于这个的内容。",
        "你能换个方式解释一下吗？",
        "关于这个，我还需要学习。",
        "有意思，请继续。",
        "我明白了，请继续。",
        "这真是个有趣的话题。"
    };
}

string EnhancedDialogueAI::getDefaultResponse() {
    vector<string> defaults = getDefaultResponses();
    return defaults[rand() % defaults.size()];
}

double EnhancedDialogueAI::calculateConfidence(const string& input, const string& response) {
    // 基于多个因素计算置信度
    double lengthConfidence = min(1.0, response.length() / 50.0);
    double knowledgeConfidence = !kb.searchKnowledge(input).empty() ? 0.8 : 0.3;
    double semanticConfidence = semanticAnalyzer.enhancedSimilarity(input, response);
    
    return (lengthConfidence + knowledgeConfidence + semanticConfidence) / 3.0;
}

void EnhancedDialogueAI::interactiveLearningWithCorrection() {
    cout << "=== 对话训练模式 ===" << endl;
    cout << "输入您的对话，我会尝试回答。" << endl;
    cout << "如果我回答错了，请输入正确的回答格式：纠正|正确回答" << endl;
    cout << "输入 'quit' 退出训练，输入 'closed' 退出当前菜单" << endl;
    
    string input;
    while (true) {
        input = getValidatedInput("\n您: ");
        
        // 检查关闭命令
        if (checkCloseCommand(input)) {
            break;
        }
        
        if (input == "quit") {
            saveKnowledge();
            userProfile.saveToFile();
            rlLearner.saveQTable();
            break;
        }
        
        try {
            // 检查是否是纠正
            if (input.find("纠正|") == 0) {
                vector<string> parts = TextUtils::split(input, '|');
                if (parts.size() >= 2 && !lastQuestion.empty()) {
                    string correctAnswer = parts[1];
                    learnFromPair(lastQuestion, correctAnswer);
                    cout << "已学习纠正: \"" << lastQuestion << "\" -> \"" << correctAnswer << "\"" << endl;
                    
                    // 强化学习更新
                    string state = getStateRepresentation(lastQuestion);
                    double reward = rlLearner.getReward("纠正", correctAnswer);
                    rlLearner.updateQValue(state, correctAnswer, reward, state, getDefaultResponses());
                    
                    saveKnowledge();
                    rlLearner.saveQTable();
                } else {
                    cout << "纠正格式错误或没有上一个问题！" << endl;
                }
            } else {
                // 记录问题
                lastQuestion = input;
                
                // 生成回答
                string response = generateEnhancedResponse(input);
                cout << "AI: " << response << endl;
                
                // 学习这个对话对
                learnFromPair(input, response);
                
                // 强化学习更新
                string state = getStateRepresentation(input);
                double reward = rlLearner.getReward(input, response);
                rlLearner.updateQValue(state, response, reward, state, getDefaultResponses());
            }
            
            // 检查自动备份
            checkAutoBackup();
            
        } catch (const exception& e) {
            errorHandler.logError("EnhancedDialogueAI", "interactiveLearningWithCorrection",
                                string("训练过程错误: ") + e.what(), 
                                ErrorHandler::MEDIUM);
            cout << "处理时发生错误，请重新输入" << endl;
        }
    }
}

void EnhancedDialogueAI::chatMode() {
    cout << "=== 对话模式 ===" << endl;
    cout << "输入 'quit' 退出对话，输入 'closed' 退出当前菜单" << endl;
    cout << "输入 'stats' 查看统计数据" << endl;
    cout << "输入 'profile' 查看用户画像" << endl;
    cout << "输入 'memory' 查看内存使用" << endl;
    cout << "输入 'errors' 查看错误报告" << endl;
    
    // 个性化问候
    cout << "\n" << userProfile.getPersonalizedGreeting() << "今天想聊什么？" << endl;
    
    string input;
    while (true) {
        input = getValidatedInput("\n您: ");
        
        // 检查关闭命令
        if (checkCloseCommand(input)) {
            break;
        }
        
        if (input == "quit") {
            userProfile.saveToFile();
            break;
        } else if (input == "stats") {
            showStats();
            continue;
        } else if (input == "profile") {
            showUserProfile();
            continue;
        } else if (input == "memory") {
            memoryMonitor.generateMemoryReport();
            continue;
        } else if (input == "errors") {
            errorHandler.generateErrorReport();
            continue;
        }
        
        try {
            string response = generateEnhancedResponse(input);
            cout << "AI: " << response << endl;
            
            // 检查自动备份
            checkAutoBackup();
            
        } catch (const exception& e) {
            errorHandler.logError("EnhancedDialogueAI", "chatMode",
                                string("生成回应失败: ") + e.what(), 
                                ErrorHandler::MEDIUM);
            cout << "抱歉，处理您的请求时出现了问题。请换个方式提问。" << endl;
        }
    }
}

void EnhancedDialogueAI::backupManagement() {
    cout << "\n=== 备份管理 ===" << endl;
    cout << "1. 创建备份" << endl;
    cout << "2. 列出备份" << endl;
    cout << "3. 恢复备份" << endl;
    cout << "4. 返回主菜单" << endl;
    
    string choice = getValidatedInput("请选择操作: ");
    
    if (choice == "1") {
        string description = getValidatedInput("输入备份描述（可选）: ");
        backupSystem.createBackup(description);
    } else if (choice == "2") {
        backupSystem.listBackups();
    } else if (choice == "3") {
        backupSystem.listBackups();
        string backupName = getValidatedInput("输入要恢复的备份名称: ");
        if (!backupName.empty()) {
            string confirm = getValidatedInput("确定要恢复备份吗？这将覆盖当前数据 (y/N): ");
            if (confirm == "y" || confirm == "Y") {
                backupSystem.restoreBackup(backupName);
            }
        }
    } else if (choice == "4") {
        return;
    } else {
        cout << "无效选择" << endl;
    }
}

void EnhancedDialogueAI::showSystemInfo() {
    cout << "\n=== 系统信息 ===" << endl;
    cout << "错误统计: " << errorHandler.getErrorCount() << " 个错误" << endl;
    cout << "知识库条目: " << knowledgeBase.size() << endl;
    cout << "用户交互次数: " << userProfile.getTotalInteractions() << endl;
    
    memoryMonitor.generateMemoryReport();
    perfMonitor.generateReport();
}

void EnhancedDialogueAI::showStats() {
    cout << "\n=== 系统统计 ===" << endl;
    cout << "知识库条目: " << knowledgeBase.size() << endl;
    cout << "词汇表大小: " << wordFrequency.size() << endl;
    cout << "智能缓存大小: " << smartCache.getSize() << endl;
    cout << "对话深度: " << contextManager.getConversationDepth() << endl;
    
    map<string, int> kbStats = kb.getStats();
    cout << "知识库文档: " << kbStats["documents"] << endl;
    cout << "知识库关键词: " << kbStats["keywords"] << endl;
}

void EnhancedDialogueAI::showUserProfile() {
    cout << "\n=== 用户画像 ===" << endl;
    cout << "用户ID: " << userProfile.getUserId() << endl;
    cout << "总交互次数: " << userProfile.getTotalInteractions() << endl;
    
    vector<string> recommendations = userProfile.getRecommendedTopics();
    if (!recommendations.empty()) {
        cout << "推荐话题: " << TextUtils::join(recommendations, ", ") << endl;
    }
    
    cout << "当前话题: " << contextManager.getCurrentTopic() << endl;
}

void EnhancedDialogueAI::showKnowledgeStats() {
    map<string, int> stats = kb.getStats();
    cout << "\n=== 知识库统计 ===" << endl;
    cout << "文档数量: " << stats["documents"] << endl;
    cout << "关键词数量: " << stats["keywords"] << endl;
    cout << "句子数量: " << stats["sentences"] << endl;
}

void EnhancedDialogueAI::showPerformanceReport() {
    perfMonitor.generateReport();
}

void EnhancedDialogueAI::setSystemMode(bool mode) {
    systemMode = mode;
}

bool EnhancedDialogueAI::isSystemMode() {
    return systemMode;
}

void EnhancedDialogueAI::saveKnowledge() {
    try {
        ofstream knowledgeFile("knowledge.dat");
        ofstream frequencyFile("frequency.dat");
        
        if (knowledgeFile.is_open()) {
            for (const auto& entry : knowledgeBase) {
                for (const string& response : entry.second) {
                    knowledgeFile << entry.first << "|" << response << endl;
                }
            }
            knowledgeFile.close();
        }
        
        if (frequencyFile.is_open()) {
            for (const auto& entry : wordFrequency) {
                frequencyFile << entry.first << "|" << entry.second << endl;
            }
            frequencyFile.close();
        }
        
    } catch (const exception& e) {
        errorHandler.logError("EnhancedDialogueAI", "saveKnowledge",
                            string("保存知识库失败: ") + e.what(), 
                            ErrorHandler::HIGH);
    }
}

void EnhancedDialogueAI::loadKnowledge() {
    try {
        ifstream knowledgeFile("knowledge.dat");
        ifstream frequencyFile("frequency.dat");
        
        if (knowledgeFile.is_open()) {
            string line;
            while (getline(knowledgeFile, line)) {
                vector<string> parts = TextUtils::split(line, '|');
                if (parts.size() >= 2) {
                    string trigger = parts[0];
                    string response = parts[1];
                    knowledgeBase[trigger].push_back(response);
                }
            }
            knowledgeFile.close();
        }
        
        if (frequencyFile.is_open()) {
            string line;
            while (getline(frequencyFile, line)) {
                vector<string> parts = TextUtils::split(line, '|');
                if (parts.size() >= 2) {
                    string word = parts[0];
                    int freq = stoi(parts[1]);
                    wordFrequency[word] = freq;
                }
            }
            frequencyFile.close();
        }
        
    } catch (const exception& e) {
        errorHandler.logError("EnhancedDialogueAI", "loadKnowledge",
                            string("加载知识库失败: ") + e.what(), 
                            ErrorHandler::HIGH);
    }
}

bool EnhancedDialogueAI::loadKnowledgeBase(const string& folderPath) {
    auto start = chrono::high_resolution_clock::now();
    
    try {
        bool result = kb.loadFromFolder(folderPath);
        
        auto end = chrono::high_resolution_clock::now();
        chrono::duration<double, milli> duration = end - start;
        perfMonitor.recordOperation("loadKnowledgeBase", duration.count());
        
        return result;
        
    } catch (const exception& e) {
        errorHandler.logError("EnhancedDialogueAI", "loadKnowledgeBase",
                            string("加载知识库失败: ") + e.what(), 
                            ErrorHandler::HIGH);
        return false;
    }
}




// ============================ 主程序实现 ============================
int main() {
    srand(time(0));
    
    // 设置控制台编码为UTF-8以支持中文
    platform::setUtf8Console();
    
    cout << "正在初始化增强版智能AI系统..." << endl;
    
    try {
        EnhancedDialogueAI ai;
        string command;
        bool systemMode = false;
        
        // 检查基础文件存在性
        bool knowledgeBaseExists = fs::exists("knowledge_base");
        bool hasTrainFiles = false;
        
        // 检查训练文件
        vector<string> trainFiles;
        try {
            for (const auto& entry : fs::directory_iterator(".")) {
                if (entry.is_regular_file()) {
                    string filename = entry.path().filename().string();
                    if (regex_match(filename, regex("train.*\\.text", regex::icase))) {
                        trainFiles.push_back(filename);
                        hasTrainFiles = true;
                    }
                }
            }
        } catch (const fs::filesystem_error& e) {
            cerr << "文件系统错误: " << e.what() << endl;
        }
        
        // 显示欢迎信息
        clearScreen();
        setColor(14); // 黄色
        cout << "==================================================" << endl;
        cout << "           增强版智能AI对话系统 v2.0" << endl;
        cout << "==================================================" << endl;
        resetColor();
        
        cout << "\n系统特性:" << endl;
        cout << "✅ 智能对话和情感分析" << endl;
        cout << "✅ 多文件学习和知识库" << endl;
        cout << "✅ 强化学习和个性化" << endl;
        cout << "✅ 内存监控和自动备份" << endl;
        cout << "✅ 错误恢复和安全验证" << endl;
        
        cout << "\n文件状态检查:" << endl;
        if (hasTrainFiles) {
            setColor(10); // 绿色
            cout << "✅ 找到 " << trainFiles.size() << " 个训练文件" << endl;
        } else {
            setColor(12); // 红色
            cout << "❌ 未找到训练文件 (train*.text)" << endl;
        }
        
        if (knowledgeBaseExists) {
            setColor(10);
            cout << "✅ knowledge_base 目录存在" << endl;
        } else {
            setColor(12);
            cout << "❌ knowledge_base 目录不存在" << endl;
        }
        resetColor();
        
        cout << "\n输入 'help' 查看所有可用命令" << endl;
        cout << "输入 'close' 关闭程序" << endl;
        
        // 主命令循环
        while (true) {
            cout << "\n" << setw(20) << setfill('=') << "" << endl;
            cout << "> ";
            getline(cin, command);
            command = TextUtils::trim(TextUtils::toLower(command));
            
            if (command == "close") {
                cout << "感谢使用增强版智能AI系统！再见！" << endl;
                delay(2);
                break;
            }
            else if (command == "closed") {
                cout << "退出当前菜单。" << endl;
                continue;
            }
            else if (command == "open") {
                clearScreen();
                setColor(11); // 青色
                cout << "=== 文件系统状态检查 ===" << endl;
                resetColor();
                
                cout << "\n训练文件检查..." << endl;
                if (!trainFiles.empty()) {
                    setColor(10);
                    cout << "✅ 找到 " << trainFiles.size() << " 个训练文件:" << endl;
                    resetColor();
                    for (const string& file : trainFiles) {
                        cout << "  📄 " << file << endl;
                    }
                } else {
                    setColor(12);
                    cout << "❌ 没有找到训练文件 (train*.text)" << endl;
                    resetColor();
                    cout << "请创建 train1.text, train2.text 等文件进行训练" << endl;
                }
                
                cout << "\n知识库检查..." << endl;
                if (knowledgeBaseExists) {
                    setColor(10);
                    cout << "✅ knowledge_base 目录存在" << endl;
                    resetColor();
                    
                    // 检查知识库中的文件
                    try {
                        int fileCount = 0;
                        for (const auto& entry : fs::directory_iterator("knowledge_base")) {
                            if (entry.is_regular_file()) {
                                fileCount++;
                                if (fileCount == 1) {
                                    cout << "知识库文件:" << endl;
                                }
                                cout << "  📚 " << entry.path().filename().string() << endl;
                            }
                        }
                        if (fileCount == 0) {
                            cout << "⚠️  knowledge_base 目录为空" << endl;
                        }
                    } catch (const fs::filesystem_error& e) {
                        cout << "❌ 无法访问 knowledge_base 目录: " << e.what() << endl;
                    }
                } else {
                    setColor(12);
                    cout << "❌ knowledge_base 目录不存在" << endl;
                    resetColor();
                    cout << "请创建 knowledge_base 目录并添加知识文件" << endl;
                }
                
                cout << "\n数据文件检查..." << endl;
                vector<string> dataFiles = {"knowledge.dat", "frequency.dat", "ai_config.cfg"};
                for (const string& file : dataFiles) {
                    if (fs::exists(file)) {
                        setColor(10);
                        cout << "✅ " << file << " 存在" << endl;
                    } else {
                        setColor(12);
                        cout << "❌ " << file << " 不存在" << endl;
                    }
                }
                resetColor();
                
                cout << "\n按回车键继续...";
                cin.get();
                clearScreen();
            }
            else if (command == "system") {
                systemMode = true;
                ai.setSystemMode(true);
                clearScreen();
                setColor(14);
                cout << "=== 系统模式已激活 ===" << endl;
                resetColor();
                cout << "高级功能已解锁，可以使用以下命令:" << endl;
                cout << "  • train    - 从文件学习" << endl;
                cout << "  • chatrain - 对话训练模式" << endl;
                cout << "  • backup   - 备份管理" << endl;
                cout << "  • sysinfo  - 系统信息" << endl;
            }
            else if (command == "train") {
                if (!systemMode) {
                    setColor(12);
                    cout << "❌ 请先输入 'system' 激活系统模式" << endl;
                    resetColor();
                    continue;
                }
                
                clearScreen();
                setColor(11);
                cout << "=== 文件学习模式 ===" << endl;
                resetColor();
                cout << "train库链接成功" << endl;
                
                if (!hasTrainFiles) {
                    setColor(12);
                    cout << "❌ 错误：没有找到训练文件 train*.text" << endl;
                    resetColor();
                    cout << "请创建训练文件后再试" << endl;
                    delay(3);
                    continue;
                }
                
                cout << "\n开始学习过程..." << endl;
                cout << "这将训练AI从文件中学习问答模式" << endl;
                cout << "学习完成后程序将自动退出" << endl;
                
                string confirm = ai.getValidatedInput("\n确认开始学习？(y/N): ");
                if (confirm == "y" || confirm == "Y") {
                    if (ai.learnFromMultipleFiles("train*.text")) {
                        showMessage("🎉 学习完成！AI已经成功学习所有训练文件", 3);
                        return 0;
                    } else {
                        showMessage("❌ 学习过程中出现错误", 3);
                    }
                } else {
                    cout << "学习已取消" << endl;
                }
            }
            else if (command == "chatrain") {
                if (!systemMode) {
                    setColor(12);
                    cout << "❌ 请先输入 'system' 激活系统模式" << endl;
                    resetColor();
                    continue;
                }
                
                clearScreen();
                setColor(11);
                cout << "=== 对话训练模式 ===" << endl;
                resetColor();
                cout << "chatrain库链接成功" << endl;
                
                // 加载知识库
                if (knowledgeBaseExists) {
                    cout << "正在加载知识库..." << endl;
                    if (ai.loadKnowledgeBase("knowledge_base")) {
                        setColor(10);
                        cout << "✅ 知识库加载成功" << endl;
                        resetColor();
                        ai.showKnowledgeStats();
                    } else {
                        setColor(12);
                        cout << "❌ 知识库加载失败" << endl;
                        resetColor();
                    }
                } else {
                    cout << "⚠️  知识库目录不存在，跳过知识库加载" << endl;
                }
                
                cout << "\n开始交互式训练..." << endl;
                cout << "在此模式下，您可以:" << endl;
                cout << "  • 与AI对话进行训练" << endl;
                cout << "  • 使用 '纠正|正确回答' 格式纠正AI的错误" << endl;
                cout << "  • 输入 'closed' 退出训练模式" << endl;
                
                delay(2);
                ai.interactiveLearningWithCorrection();
                clearScreen();
            }
            else if (command == "chat") {
                clearScreen();
                setColor(11);
                cout << "=== 智能对话模式 ===" << endl;
                resetColor();
                cout << "chat库链接成功" << endl;
                
                // 加载知识库
                if (knowledgeBaseExists) {
                    cout << "正在加载知识库..." << endl;
                    if (ai.loadKnowledgeBase("knowledge_base")) {
                        setColor(10);
                        cout << "✅ 知识库加载成功" << endl;
                        resetColor();
                        ai.showKnowledgeStats();
                    } else {
                        setColor(12);
                        cout << "❌ 知识库加载失败" << endl;
                        resetColor();
                    }
                } else {
                    cout << "⚠️  知识库目录不存在，跳过知识库加载" << endl;
                }
                
                cout << "\n开始智能对话..." << endl;
                cout << "在此模式下，您可以:" << endl;
                cout << "  • 与AI进行自然对话" << endl;
                cout << "  • 使用 'stats' 查看统计数据" << endl;
                cout << "  • 使用 'profile' 查看用户画像" << endl;
                cout << "  • 使用 'memory' 查看内存使用" << endl;
                cout << "  • 输入 'closed' 退出对话模式" << endl;
                
                delay(2);
                ai.chatMode();
                clearScreen();
            }
            else if (command == "backup") {
                if (!systemMode) {
                    setColor(12);
                    cout << "❌ 请先输入 'system' 激活系统模式" << endl;
                    resetColor();
                    continue;
                }
                
                clearScreen();
                ai.backupManagement();
            }
            else if (command == "sysinfo") {
                clearScreen();
                setColor(11);
                cout << "=== 系统信息面板 ===" << endl;
                resetColor();
                ai.showSystemInfo();
            }
            else if (command == "performance") {
                clearScreen();
                setColor(11);
                cout << "=== 性能监控报告 ===" << endl;
                resetColor();
                ai.showPerformanceReport();
            }
            else if (command == "help") {
                clearScreen();
                setColor(14);
                cout << "=== 增强版智能AI系统 - 命令帮助 ===" << endl;
                resetColor();
                
                cout << "\n🔍 基础命令:" << endl;
                cout << "  open     - 检查文件系统状态" << endl;
                cout << "  system   - 激活系统模式（解锁高级功能）" << endl;
                cout << "  help     - 显示此帮助信息" << endl;
                cout << "  close    - 关闭程序" << endl;
                
                cout << "\n🎓 学习与训练:" << endl;
                cout << "  train    - 从文件学习（需系统模式）" << endl;
                cout << "  chatrain - 对话训练模式（需系统模式）" << endl;
                cout << "  chat     - 普通对话模式" << endl;
                
                cout << "\n⚙️  系统管理:" << endl;
                cout << "  backup      - 备份管理（需系统模式）" << endl;
                cout << "  sysinfo     - 系统信息" << endl;
                cout << "  performance - 性能报告" << endl;
                
                cout << "\n🔄 导航命令:" << endl;
                cout << "  closed - 退出当前菜单" << endl;
                cout << "  quit   - 在对话模式中退出" << endl;
                
                cout << "\n💡 对话模式内命令:" << endl;
                cout << "  stats   - 查看统计数据" << endl;
                cout << "  profile - 查看用户画像" << endl;
                cout << "  memory  - 查看内存使用" << endl;
                cout << "  errors  - 查看错误报告" << endl;
                
                cout << "\n📝 训练格式:" << endl;
                cout << "  纠正|正确回答 - 在chatrain模式中纠正AI的回答" << endl;
            }
            else if (command == "quit" || command == "exit") {
                cout << "感谢使用！再见！" << endl;
                break;
            }
            else if (command.empty()) {
                // 空命令，不做任何事
            }
            else {
                setColor(12);
                cout << "❌ 未知命令: " << command << endl;
                resetColor();
                cout << "输入 'help' 查看可用命令" << endl;
            }
            
            // 重置颜色
            resetColor();
        }
        
    } catch (const exception& e) {
        setColor(12);
        cerr << "\n💥 程序发生严重错误: " << e.what() << endl;
        resetColor();
        cerr << "程序即将退出..." << endl;
        delay(5);
        return 1;
    } catch (...) {
        setColor(12);
        cerr << "\n💥 程序发生未知严重错误" << endl;
        resetColor();
        cerr << "程序即将退出..." << endl;
        delay(5);
        return 1;
    }
    
    return 0;
}
