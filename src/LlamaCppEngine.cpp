#include "LlamaCppEngine.h"

#include <algorithm>
#include <fstream>
#include <iostream>
#include <vector>

#ifdef EDAI_ENABLE_LLAMA
#include "llama.h"
#endif

#ifdef EDAI_ENABLE_LLAMA
namespace {

// Keeps small models on the JSON contract: they can still choose the content,
// but the sampler rejects anything that is not this object shape.
const char* kJsonReplyGrammar = R"GBNF(
root ::= "{" ws "\"action\"" ws ":" ws string ws "," ws "\"dialogue\"" ws ":" ws string (ws "," ws "\"emotion\"" ws ":" ws string)? (ws "," ws "\"state\"" ws ":" ws object)? ws "}"
string ::= "\"" ( [^"\\] | "\\" ( ["\\/bfnrt] | "u" [0-9a-fA-F] [0-9a-fA-F] [0-9a-fA-F] [0-9a-fA-F] ) )* "\""
object ::= "{" ws (string ws ":" ws string (ws "," ws string ws ":" ws string)*)? ws "}"
ws ::= [ \t\n\r]*
)GBNF";

}  // namespace
#endif

LlamaCppEngine::LlamaCppEngine(const LlmConfig& config)
    : config_(config),
      ready_(false),
      model_(nullptr),
      ctx_(nullptr),
      auxCtx_(nullptr),
      auxCtxSize_(0),
      sampler_(nullptr),
      jsonSampler_(nullptr),
      jsonMode_(false) {
    load();
}

LlamaCppEngine::~LlamaCppEngine() {
    unload();
}

int LlamaCppEngine::commonPrefixLength(const std::vector<int>& a,
                                       const std::vector<int>& b) {
    const std::size_t n = a.size() < b.size() ? a.size() : b.size();
    std::size_t i = 0;
    while (i < n && a[i] == b[i]) {
        ++i;
    }
    return static_cast<int>(i);
}

bool LlamaCppEngine::isReady() const {
    return ready_;
}

std::string LlamaCppEngine::lastError() const {
    return lastError_;
}

void LlamaCppEngine::load() {
#ifndef EDAI_ENABLE_LLAMA
    lastError_ = "llama.cpp 未编译进本构建（请用 -DEDAI_ENABLE_LLAMA=ON）";
    ready_ = false;
    return;
#else
    if (!config_.enabled) {
        lastError_ = "LlmConfig.enabled=false，跳过模型加载";
        ready_ = false;
        return;
    }

    std::ifstream modelFile(config_.modelPath, std::ios::binary);
    if (!modelFile.good()) {
        lastError_ = "模型文件不存在: " + config_.modelPath;
        ready_ = false;
        return;
    }
    modelFile.close();

    llama_backend_init();

    llama_model_params modelParams = llama_model_default_params();
    modelParams.n_gpu_layers = config_.nGpuLayers;
    modelParams.load_mode =
        config_.useMmap ? LLAMA_LOAD_MODE_MMAP : LLAMA_LOAD_MODE_NONE;

    llama_model* model = llama_model_load_from_file(config_.modelPath.c_str(), modelParams);
    model_ = model;
    if (model_ == nullptr) {
        lastError_ = "llama_model_load_from_file 失败: " + config_.modelPath;
        llama_backend_free();
        ready_ = false;
        return;
    }

    llama_context_params ctxParams = llama_context_default_params();
    ctxParams.n_ctx = config_.nCtx;
    ctxParams.n_batch = config_.nCtx;
    ctxParams.n_threads = config_.nThreads;
    ctxParams.n_threads_batch = config_.nThreads;

    llama_context* context = llama_init_from_model(model, ctxParams);
    ctx_ = context;
    if (ctx_ == nullptr) {
        lastError_ = "llama_init_from_model 失败";
        unload();
        return;
    }

    // Auxiliary prompts are short. A separate context keeps their KV cache
    // from evicting the main conversation prefix; model weights are shared.
    if (config_.nCtx > 256) {
        llama_context_params auxParams = ctxParams;
        auxParams.n_ctx = std::min(config_.nCtx, 1024);
        auxParams.n_batch = auxParams.n_ctx;
        auxCtx_ = llama_init_from_model(model, auxParams);
        if (auxCtx_ != nullptr) {
            auxCtxSize_ = auxParams.n_ctx;
            std::cerr << "[KV] auxiliary context ready, n_ctx=" << auxCtxSize_
                      << std::endl;
        } else {
            std::cerr << "[KV] auxiliary context unavailable; auxiliary prompts "
                         "will use the main cache"
                      << std::endl;
        }
    }

    ready_ = true;
    rebuildSampler();
    lastError_.clear();
#endif
}

void LlamaCppEngine::setJsonMode(bool enabled) {
    jsonMode_ = enabled;
}

void LlamaCppEngine::rebuildSampler() {
#ifdef EDAI_ENABLE_LLAMA
    if (sampler_ != nullptr) {
        llama_sampler_free(static_cast<llama_sampler*>(sampler_));
        sampler_ = nullptr;
    }
    if (jsonSampler_ != nullptr) {
        llama_sampler_free(static_cast<llama_sampler*>(jsonSampler_));
        jsonSampler_ = nullptr;
    }
    if (model_ == nullptr) {
        return;
    }

    auto makeChain = [this](bool withGrammar) {
        llama_sampler_chain_params samplerParams =
            llama_sampler_chain_default_params();
        llama_sampler* chain = llama_sampler_chain_init(samplerParams);
        if (withGrammar) {
            const llama_vocab* vocab =
                llama_model_get_vocab(static_cast<llama_model*>(model_));
            llama_sampler* grammar =
                llama_sampler_init_grammar(vocab, kJsonReplyGrammar, "root");
            if (grammar != nullptr) {
                llama_sampler_chain_add(chain, grammar);
            } else {
                std::cerr << "[JSON] grammar 初始化失败，回退自由生成" << std::endl;
            }
        }
        llama_sampler_chain_add(chain, llama_sampler_init_temp(config_.temperature));
        llama_sampler_chain_add(chain, llama_sampler_init_top_p(config_.topP, 1));
        llama_sampler_chain_add(chain, llama_sampler_init_dist(LLAMA_DEFAULT_SEED));
        return chain;
    };

    sampler_ = makeChain(false);
    jsonSampler_ = makeChain(true);
#endif
}

void LlamaCppEngine::unload() {
#ifdef EDAI_ENABLE_LLAMA
    if (sampler_ != nullptr) {
        llama_sampler_free(static_cast<llama_sampler*>(sampler_));
        sampler_ = nullptr;
    }
    if (jsonSampler_ != nullptr) {
        llama_sampler_free(static_cast<llama_sampler*>(jsonSampler_));
        jsonSampler_ = nullptr;
    }
    if (auxCtx_ != nullptr) {
        llama_free(static_cast<llama_context*>(auxCtx_));
        auxCtx_ = nullptr;
    }
    auxCtxSize_ = 0;
    if (ctx_ != nullptr) {
        llama_free(static_cast<llama_context*>(ctx_));
        ctx_ = nullptr;
    }
    if (model_ != nullptr) {
        llama_model_free(static_cast<llama_model*>(model_));
        model_ = nullptr;
        llama_backend_free();
    }
#endif
    cachedPromptTokens_.clear();
    auxCachedPromptTokens_.clear();
    ready_ = false;
}

std::string LlamaCppEngine::generate(const std::string& prompt) {
    std::string output;
    generateStream(prompt, [&output](const std::string& piece) {
        output += piece;
    });
    return output;
}

void LlamaCppEngine::generateStream(const std::string& prompt, TokenCallback callback,
                                    bool jsonMode) {
    generateStreamImpl(ctx_, config_.nCtx, config_.nPredict, "",
                       &cachedPromptTokens_, prompt, callback, jsonMode);
}

std::string LlamaCppEngine::generateAuxiliary(const std::string& prompt) {
    std::string output;
    auto callback = [&output](const std::string& piece) {
        output += piece;
    };
    if (auxCtx_ != nullptr && auxCtxSize_ > 0) {
        const int auxiliaryPredict = std::min(config_.nPredict, 64);
        generateStreamImpl(auxCtx_, auxCtxSize_, auxiliaryPredict, "aux",
                           &auxCachedPromptTokens_, prompt, callback, false);
    } else {
        // Small-context builds may not allocate the auxiliary context. Keep
        // intent classification working, even though it shares the main cache.
        generateStream(prompt, callback);
    }
    return output;
}

void LlamaCppEngine::generateStreamImpl(void* contextPtr, int nCtx, int nPredict,
                                        const char* label,
                                        std::vector<int>* cachedTokens,
                                        const std::string& prompt,
                                        TokenCallback callback, bool jsonMode) {
#ifndef EDAI_ENABLE_LLAMA
    (void)contextPtr;
    (void)nCtx;
    (void)nPredict;
    (void)label;
    (void)cachedTokens;
    (void)prompt;
    (void)callback;
    (void)jsonMode;
    lastError_ = "llama.cpp 未编译进本构建（请用 -DEDAI_ENABLE_LLAMA=ON）";
    return;
#else
    const bool useJsonGrammar =
        jsonMode || ((label == nullptr || label[0] == '\0') && jsonMode_);
    void* selectedSampler = useJsonGrammar ? jsonSampler_ : sampler_;
    if (!ready_ || model_ == nullptr || contextPtr == nullptr ||
        cachedTokens == nullptr || selectedSampler == nullptr) {
        if (lastError_.empty()) {
            lastError_ = "LlamaCppEngine 未就绪";
        }
        return;
    }

    llama_model* model = static_cast<llama_model*>(model_);
    llama_context* context = static_cast<llama_context*>(contextPtr);
    llama_sampler* sampler = static_cast<llama_sampler*>(selectedSampler);
    const llama_vocab* vocab = llama_model_get_vocab(model);
    if (vocab == nullptr) {
        lastError_ = "llama_model_get_vocab 失败";
        return;
    }

    const int promptLen = static_cast<int>(prompt.size());
    const int nPromptTokens = -llama_tokenize(vocab, prompt.c_str(), promptLen, nullptr, 0, true, true);
    if (nPromptTokens <= 0) {
        lastError_ = "llama_tokenize 失败，无法计算 prompt token 数";
        return;
    }
    if (nPromptTokens >= nCtx) {
        lastError_ = "prompt 过长，超过 n_ctx=" + std::to_string(nCtx);
        return;
    }

    std::vector<llama_token> tokens(static_cast<std::size_t>(nPromptTokens));
    const int written = llama_tokenize(
        vocab, prompt.c_str(), promptLen, tokens.data(), nPromptTokens, true, true);
    if (written != nPromptTokens) {
        lastError_ = "llama_tokenize 写入数量与预期不符";
        return;
    }

    std::vector<int> promptIds;
    promptIds.reserve(tokens.size());
    for (std::size_t i = 0; i < tokens.size(); ++i) {
        promptIds.push_back(static_cast<int>(tokens[i]));
    }

    const int prefix = commonPrefixLength(*cachedTokens, promptIds);
    int nReuse = prefix;
    if (nReuse == nPromptTokens && nReuse > 0) {
        --nReuse;
    }
    if (prefix > 0) {
        std::cerr << "[KV] ";
        if (label != nullptr && label[0] != '\0') {
            std::cerr << label << " ";
        }
        std::cerr << "prefix cache hit, 复用 " << prefix << " tokens" << std::endl;
    }

    if (!llama_memory_seq_rm(llama_get_memory(context), 0, nReuse, -1)) {
        lastError_ = "llama_memory_seq_rm 失败，无法清理 KV cache";
        cachedTokens->clear();
        return;
    }

    llama_sampler_reset(sampler);

    if (nReuse < nPromptTokens) {
        llama_batch batch = llama_batch_get_one(tokens.data() + nReuse, nPromptTokens - nReuse);
        if (llama_decode(context, batch) != 0) {
            lastError_ = "llama_decode 失败（prompt 阶段）";
            cachedTokens->clear();
            return;
        }
    }

    std::string output;
    output.reserve(static_cast<std::size_t>(std::max(1, nPredict)) * 4);
    int nPos = nPromptTokens;
    for (int i = 0; i < nPredict; ++i) {
        const llama_token id = llama_sampler_sample(sampler, context, -1);
        if (llama_vocab_is_eog(vocab, id)) {
            break;
        }

        char pieceBuf[256];
        const int pieceLen = llama_token_to_piece(vocab, id, pieceBuf, sizeof(pieceBuf), 0, true);
        if (pieceLen < 0) {
            lastError_ = "llama_token_to_piece 失败";
            cachedTokens->clear();
            return;
        }
        const std::string piece(pieceBuf, static_cast<std::size_t>(pieceLen));
        output += piece;
        if (callback) {
            callback(piece);
        }

        ++nPos;
        if (nPos >= nCtx) {
            break;
        }
        llama_token next = id;
        llama_batch batch = llama_batch_get_one(&next, 1);
        if (llama_decode(context, batch) != 0) {
            lastError_ = "llama_decode 失败（生成阶段）";
            cachedTokens->clear();
            return;
        }
    }

    if (output.empty()) {
        lastError_ = "模型推理返回空文本";
        cachedTokens->clear();
        return;
    }
    *cachedTokens = promptIds;
    lastError_.clear();
#endif
}
