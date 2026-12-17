#ifndef EDAI_INTENT_CLASSIFIER_H
#define EDAI_INTENT_CLASSIFIER_H

#include "ILlmEngine.h"

#include <string>

class IntentClassifier {
public:
    enum class Kind {
        None,
        StartQuest,
        AddItem,
        SearchMemory
    };

    struct Result {
        Kind kind;
        std::string action;
        std::string argument;
        std::string raw;
        bool found;
    };

    IntentClassifier();
    explicit IntentClassifier(ILlmEngine* engine);

    void setEngine(ILlmEngine* engine);
    ILlmEngine* engine() const;

    static std::string buildPrompt(const std::string& userInput);
    static Result parseOutput(const std::string& text);
    Result classify(const std::string& userInput) const;

private:
    ILlmEngine* engine_;

    static std::string trim(const std::string& text);
    static Result noneResult(const std::string& raw);
};

#endif
