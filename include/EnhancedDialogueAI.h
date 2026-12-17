#ifndef ENHANCED_DIALOGUE_AI_H
#define ENHANCED_DIALOGUE_AI_H

#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <map>
#include <set>
#include <algorithm>
#include <cstdlib>
#include <ctime>
#include <sstream>
#include <thread>
#include <chrono>
#include <filesystem>
#include "platform/Platform.h"
#include <cmath>
#include <queue>
#include <regex>
#include <stack>
#include <cwchar>
#include <iomanip>

using namespace std;
namespace fs = filesystem;

// ============================ 前置声明 ============================
class MemoryMonitor;
class BackupSystem;
class InputValidator;
class ErrorHandler;
class ConfigurationManager;
class PerformanceMonitor;
class UserProfile;
class AdvancedSentimentAnalyzer;
class ReinforcementLearner;
class AdvancedTextProcessor;
class EnhancedSemanticAnalyzer;
class SmartResponseGenerator;
class AdvancedContextManager;
class IntelligentCache;
class MultiFormatReader;
class KnowledgeBase;
class EnhancedDialogueAI;

// ============================ 内存监控类 ============================
class MemoryMonitor {
private:
    size_t initialMemory;
    map<string, size_t> componentMemory;
    
public:
    MemoryMonitor();
    size_t getCurrentMemoryUsage();
    void recordComponentMemory(const string& component, size_t size);
    void generateMemoryReport();
    string formatMemorySize(size_t bytes);
};

// ============================ 备份系统类 ============================
class BackupSystem {
private:
    string backupFolder;
    int maxBackups;
    
    void createBackupFolder();
    void cleanupOldBackups();
    string sanitizeFilename(const string& name);
    
public:
    BackupSystem();
    bool createBackup(const string& description = "");
    void listBackups();
    bool restoreBackup(const string& backupName);
};

// ============================ 输入验证类 ============================
class InputValidator {
public:
    struct ValidationResult {
        bool isValid;
        string errorMessage;
        string sanitizedInput;
    };
    
    ValidationResult validateInput(const string& input, int maxLength = 1000);
    
private:
    bool containsDangerousCharacters(const string& input);
    bool containsSQLInjectionPatterns(const string& input);
    bool containsScriptInjectionPatterns(const string& input);
    string sanitizeInput(const string& input);
};

// ============================ 错误处理类 ============================
class ErrorHandler {
private:
    ofstream errorLog;
    int errorCount;
    
    string getCurrentTime();
    void setColor(int color);
    void resetColor();
    void handleCriticalError(const string& component, const string& errorMessage);
    
public:
    enum ErrorSeverity {
        LOW, MEDIUM, HIGH, CRITICAL
    };
    
    ErrorHandler();
    ~ErrorHandler();
    
    void logError(const string& component, const string& operation, 
                  const string& errorMessage, ErrorSeverity severity = MEDIUM);
    int getErrorCount() const;
    void generateErrorReport();
};

// ============================ 文本处理工具 ============================
namespace TextUtils {
    string toLower(const string& str);
    string trim(const string& str);
    vector<string> split(const string& str, char delimiter);
    vector<string> tokenize(const string& text);
    bool contains(const string& str, const string& substr);
    string join(const vector<string>& elements, const string& delimiter);
    void replace(string& str, const string& from, const string& to);
}

// ============================ 工具函数 ============================
void clearScreen();
void delay(int seconds);
void showMessage(const string& message, int seconds);
void setColor(int color);
void resetColor();

// ============================ 配置系统 ============================
class ConfigurationManager {
private:
    map<string, string> config;
    string configFile;
    ErrorHandler& errorHandler;
    
public:
    ConfigurationManager(ErrorHandler& eh);
    void loadConfig();
    void createDefaultConfig();
    void saveConfig();
    
    string getString(const string& key, const string& defaultValue = "");
    int getInt(const string& key, int defaultValue = 0);
    double getDouble(const string& key, double defaultValue = 0.0);
    bool getBool(const string& key, bool defaultValue = false);
    void setValue(const string& key, const string& value);
};

// ============================ 性能监控 ============================
class PerformanceMonitor {
private:
    map<string, vector<double>> responseTimes;
    map<string, int> operationCounts;
    map<string, int> errorCounts;
    time_t startTime;
    
    double calculateAverage(const vector<double>& values);
    
public:
    PerformanceMonitor();
    void recordOperation(const string& operation, double timeMs);
    void recordError(const string& operation);
    void generateReport();
};

// ============================ 用户画像 ============================
class UserProfile {
private:
    string userId;
    map<string, int> topicInterests;
    map<string, string> personalInfo;
    vector<string> conversationHistory;
    int totalInteractions;
    
public:
    UserProfile(const string& id = "default");
    void updateInterests(const string& topic);
    void addPersonalInfo(const string& key, const string& value);
    void recordConversation(const string& userInput, const string& aiResponse);
    vector<string> getRecommendedTopics();
    string getPersonalizedGreeting();
    string getUserId() const;
    int getTotalInteractions() const;
    void saveToFile();
    void loadFromFile();
};

// ============================ 情感分析增强 ============================
class AdvancedSentimentAnalyzer {
private:
    map<string, double> sentimentLexicon;
    map<string, vector<string>> emotionalPatterns;
    
    void initializeSentimentLexicon();
    void initializeEmotionalPatterns();
    string classifyEmotion(double score, const vector<string>& keyWords, const string& text);
    double calculateConfidence(int emotionWordCount, int totalWordCount);
    
public:
    struct SentimentResult {
        double score;
        string emotion;
        double confidence;
        vector<string> keyEmotionalWords;
    };
    
    AdvancedSentimentAnalyzer();
    SentimentResult analyzeDetailed(const string& text);
};

// ============================ 强化学习 ============================
class ReinforcementLearner {
private:
    map<string, map<string, double>> qTable;
    double learningRate;
    double discountFactor;
    double explorationRate;
    double explorationDecay;
    
public:
    ReinforcementLearner(double lr = 0.1, double df = 0.9, double er = 0.3, double ed = 0.995);
    string selectBestAction(const string& state, const vector<string>& possibleActions);
    void updateQValue(const string& state, const string& action, 
                     double reward, const string& nextState, const vector<string>& nextActions);
    double getReward(const string& userResponse, const string& aiAction);
    void saveQTable();
    void loadQTable();
};

// ============================ 高级文本处理 ============================
class AdvancedTextProcessor {
private:
    map<string, int> wordImportance;
    set<string> synonyms;
    
    void initializeSynonyms();
    void initializeWordWeights();
    string expandSynonyms(const string& word);
    
public:
    AdvancedTextProcessor();
    vector<string> intelligentTokenize(const string& text);
};

// ============================ 增强语义分析 ============================
class EnhancedSemanticAnalyzer {
private:
    map<string, vector<string>> semanticGroups;
    
    void initializeSemanticGroups();
    double calculateBaseSimilarity(const vector<string>& tokens1, const vector<string>& tokens2);
    double calculateSemanticSimilarity(const vector<string>& tokens1, const vector<string>& tokens2);
    bool areSemanticallyRelated(const string& word1, const string& word2);
    double calculateStructuralSimilarity(const string& text1, const string& text2);
    
public:
    EnhancedSemanticAnalyzer();
    double enhancedSimilarity(const string& text1, const string& text2);
};

// ============================ 智能回答生成器 ============================
class SmartResponseGenerator {
private:
    map<string, vector<string>> responseTemplates;
    map<string, string> questionPatterns;
    
    void initializeTemplates();
    void initializePatterns();
    string detectQuestionType(const string& input);
    string selectTemplate(const string& questionType, const string& input, const string& emotion);
    string fillTemplate(const string& template, const string& input, 
                       const string& knowledge, const UserProfile& profile, const string& emotion);
    
    string getTimeGreeting();
    string getUserStatus(const UserProfile& profile);
    string extractTopic(const string& input);
    string enhanceKnowledge(const string& knowledge);
    string generateExplanation(const string& knowledge);
    string getEnthusiasticResponse();
    string getFollowupSuggestion(const string& input);
    string getEncouragingWords();
    string getEmotionalResponse(const string& emotion);
    string getSupportWords(const string& emotion);
    string getAdviceWords(const string& emotion);
    
public:
    SmartResponseGenerator();
    string generateSmartResponse(const string& input, const string& knowledge, 
                                const UserProfile& profile, const string& emotion = "");
};

// ============================ 高级上下文管理 ============================
class AdvancedContextManager {
private:
    struct ConversationContext {
        string currentTopic;
        string lastUserIntent;
        string lastAIIntent;
        map<string, string> mentionedEntities;
        int conversationDepth;
        vector<string> recentQuestions;
    };
    
    ConversationContext context;
    stack<ConversationContext> contextHistory;
    
    string detectTopic(const string& input);
    string detectIntent(const string& text);
    bool isQuestion(const string& text);
    bool isGreeting(const string& text);
    bool isSimilarToRecentQuestion(const string& input);
    
public:
    AdvancedContextManager();
    void updateContext(const string& userInput, const string& aiResponse);
    string getContextualResponse(const string& input, const string& baseResponse);
    void revertContext();
    string getCurrentTopic() const;
    int getConversationDepth() const;
};

// ============================ 智能缓存系统 ============================
class IntelligentCache {
private:
    struct CacheEntry {
        string response;
        time_t timestamp;
        int accessCount;
        double confidence;
    };
    
    map<string, CacheEntry> cache;
    int maxSize;
    double similarityThreshold;
    
    void removeLeastUsed();
    
public:
    IntelligentCache(int size = 1000, double threshold = 0.8);
    string getIntelligentResponse(const string& query);
    void cacheResponse(const string& query, const string& response, double confidence = 1.0);
    void cleanup();
    int getSize() const;
};

// ============================ 文件格式支持扩展 ============================
class MultiFormatReader {
private:
    vector<string> readTextFile(const string& filepath);
    vector<string> readCSVFile(const string& filepath);
    vector<string> readMarkdownFile(const string& filepath);
    
public:
    vector<string> readDocument(const string& filepath);
};

// ============================ 知识库管理 ============================
class KnowledgeBase {
private:
    map<string, vector<string>> knowledgeData;
    map<string, string> documentContent;
    MultiFormatReader formatReader;
    
    void indexDocument(const vector<string>& content, const string& docName);
    vector<string> splitIntoSentences(const string& text);
    vector<string> extractKeywords(const string& sentence);
    
public:
    bool loadFromFolder(const string& folderPath);
    bool loadDocument(const string& filepath, const string& docName);
    string searchKnowledge(const string& query);
    map<string, int> getStats();
};

// ============================ 主AI类 ============================
class EnhancedDialogueAI {
private:
    // 核心数据
    map<string, vector<string>> knowledgeBase;
    map<string, int> wordFrequency;
    set<string> stopWords;
    string lastQuestion;
    bool systemMode;
    
    // 系统组件
    ErrorHandler errorHandler;
    ConfigurationManager config;
    MemoryMonitor memoryMonitor;
    BackupSystem backupSystem;
    InputValidator inputValidator;
    PerformanceMonitor perfMonitor;
    UserProfile userProfile;
    AdvancedSentimentAnalyzer sentimentAnalyzer;
    ReinforcementLearner rlLearner;
    AdvancedTextProcessor textProcessor;
    EnhancedSemanticAnalyzer semanticAnalyzer;
    SmartResponseGenerator responseGenerator;
    AdvancedContextManager contextManager;
    IntelligentCache smartCache;
    KnowledgeBase kb;
    
    // 备份相关
    time_t lastBackupTime;
    
    // 私有方法
    void initializeStopWords();
    string extractTrigger(const vector<string>& tokens);
    string extractTopic(const string& text);
    void learnFromPair(const string& question, const string& answer);
    string generateEmotionalResponse(const string& input, const AdvancedSentimentAnalyzer::SentimentResult& sentiment);
    string getStateRepresentation(const string& input);
    vector<string> getDefaultResponses();
    string getDefaultResponse();
    double calculateConfidence(const string& input, const string& response);
    void checkAutoBackup();
    
public:
    EnhancedDialogueAI();
    
    // 核心功能
    bool checkCloseCommand(const string& input);
    string getValidatedInput(const string& prompt = "");
    bool learnFromMultipleFiles(const string& filePattern = "train*.text");
    bool learnFromSingleFile(const string& filename);
    string generateEnhancedResponse(const string& input);
    void interactiveLearningWithCorrection();
    void chatMode();
    
    // 系统管理
    void setSystemMode(bool mode);
    bool isSystemMode();
    void backupManagement();
    void showSystemInfo();
    void showStats();
    void showUserProfile();
    void showKnowledgeStats();
    void showPerformanceReport();
    
    // 文件操作
    void saveKnowledge();
    void loadKnowledge();
    bool loadKnowledgeBase(const string& folderPath);
};

#endif // ENHANCED_DIALOGUE_AI_H
