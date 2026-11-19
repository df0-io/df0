/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#include "backend.hpp"

#include <llama.h>

#include <algorithm>
#include <cmath>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "../../../error_tags.h"
#include "../../../throw_if.h"

namespace df0::ai::llama_cpp::outlined
{

namespace
{

struct llama_model_deleter
{
    void operator()(llama_model* ptr) const noexcept
    {
        if (ptr)
            llama_model_free(ptr);
    }
};

struct llama_context_deleter
{
    void operator()(llama_context* ptr) const noexcept
    {
        if (ptr)
            llama_free(ptr);
    }
};

struct llama_sampler_deleter
{
    void operator()(llama_sampler* ptr) const noexcept
    {
        if (ptr)
            llama_sampler_free(ptr);
    }
};

using model_handle = std::unique_ptr<llama_model, llama_model_deleter>;
using context_handle = std::unique_ptr<llama_context, llama_context_deleter>;
using sampler_handle = std::unique_ptr<llama_sampler, llama_sampler_deleter>;

std::mutex g_backend_mutex;
std::condition_variable g_backend_cv;
std::size_t g_runner_count = 0;
std::size_t g_active_calls = 0;
void suppress_llama_log(ggml_log_level /*level*/, const char* /*text*/, void* /*user*/)
{
    // Llama.cpp logs are intentionally suppressed inside the outlined backend.
    // Errors are reported through return-code checks and `throw_if`.
}

struct global_guard
{
    global_guard()
    {
        std::lock_guard<std::mutex> lock(g_backend_mutex);
        if (g_runner_count++ == 0)
        {
            llama_backend_init();
            llama_log_set(suppress_llama_log, nullptr);
        }
    }

    ~global_guard()
    {
        std::unique_lock<std::mutex> lock(g_backend_mutex);
        if (--g_runner_count == 0)
        {
            g_backend_cv.wait(lock, [] { return g_active_calls == 0; });
            llama_backend_free();
        }
    }

    global_guard(const global_guard&) = delete;
    global_guard& operator=(const global_guard&) = delete;
};

struct call_guard
{
    call_guard()
    {
        std::lock_guard<std::mutex> lock(g_backend_mutex);
        ++g_active_calls;
    }

    ~call_guard()
    {
        std::lock_guard<std::mutex> lock(g_backend_mutex);
        if (--g_active_calls == 0 && g_runner_count == 0)
        {
            g_backend_cv.notify_all();
        }
    }

    call_guard(const call_guard&) = delete;
    call_guard& operator=(const call_guard&) = delete;
};

} // namespace

} // namespace df0::ai::llama_cpp::outlined

namespace df0
{

template <>
struct pimpl_impl<ai::llama_cpp::outlined::backend>
    : pimpl_impl_base
{
    using outlined = ai::llama_cpp::outlined;

    std::recursive_mutex model_mutex;
    outlined::global_guard guard;
    ai::model_inference_config config;
    outlined::model_handle model{nullptr};
    outlined::context_handle ctx{nullptr};
    outlined::sampler_handle sampler{nullptr};
    const llama_vocab* vocab = nullptr;

    explicit pimpl_impl(const ai::model_inference_config& cfg)
        : config(cfg)
    {}

    void ensure_model_loaded()
    {
        std::lock_guard<std::recursive_mutex> lock(model_mutex);
        if (model)
            return;

        llama_model_params model_params = llama_model_default_params();
        auto u8_model_path = config.model_path.u8string();
        std::string model_path(reinterpret_cast<const char*>(u8_model_path.data()),
                               u8_model_path.size());
        model.reset(llama_model_load_from_file(model_path.c_str(), model_params));

        throw_if(!model, "Failed to load llama model.", errors::program_corrupted{});
        vocab = llama_model_get_vocab(model.get());

        llama_context_params ctx_params = llama_context_default_params();
        ctx_params.n_ctx = config.n_ctx.get();
        ctx_params.n_batch = config.n_batch.get();
        ctx_params.n_threads = config.n_threads.get();
        ctx_params.embeddings = true;

        ctx.reset(llama_init_from_model(model.get(), ctx_params));
        throw_if(!ctx, "Failed to create llama context.", errors::program_corrupted{});

        llama_sampler_chain_params sp = llama_sampler_chain_default_params();
        sampler.reset(llama_sampler_chain_init(sp));
        throw_if(!sampler, "Failed to create sampler.", errors::program_corrupted{});

        llama_sampler_chain_add(sampler.get(),
                                llama_sampler_init_min_p(config.min_probability.get(), 1));
        llama_sampler_chain_add(sampler.get(), llama_sampler_init_temp(config.temp.get()));
        llama_sampler_chain_add(sampler.get(), llama_sampler_init_dist(LLAMA_DEFAULT_SEED));

        if (!config.grammar.empty())
        {
            const llama_vocab* model_vocab = llama_model_get_vocab(model.get());
            llama_sampler_chain_add(
                sampler.get(),
                llama_sampler_init_grammar(model_vocab, config.grammar.c_str(),
                                           config.grammar_root.c_str()));
        }
    }

    void reset()
    {
        llama_memory_t mem = llama_get_memory(ctx.get());
        llama_memory_seq_rm(mem, -1, -1, -1);
        llama_sampler_reset(sampler.get());
    }

    void llama_unload()
    {
        std::lock_guard<std::recursive_mutex> lock(model_mutex);
        sampler.reset();
        ctx.reset();
        model.reset();
    }

    std::string build_prompt(const std::string& user_input) const
    {
        std::vector<llama_chat_message> messages = {
            {"system", config.system_prompt.c_str()},
            {"user", user_input.c_str()}};

        std::string prompt;
        const char* tmpl = llama_model_chat_template(model.get(), nullptr);

        if (tmpl)
        {
            int32_t req = llama_chat_apply_template(tmpl, messages.data(), messages.size(),
                                                    true, nullptr, 0);
            throw_if(req <= 0, "Template size query failed", errors::program_logic{});

            std::vector<char> formatted(req + 1, '\0');
            int32_t written = llama_chat_apply_template(tmpl, messages.data(), messages.size(),
                                                        true, formatted.data(), formatted.size());
            throw_if(written <= 0, "Template formatting failed", errors::program_logic{});

            prompt.assign(formatted.data(), written);
        }
        else
        {
            // Fallback ChatML template.
            prompt = "<|im_start|>system\n" + config.system_prompt +
                     "\n"
                     "<|im_end|>\n"
                     "<|im_start|>user\n" +
                     user_input +
                     "\n"
                     "<|im_end|>\n"
                     "<|im_start|>assistant\n";
        }
        return prompt;
    }

    std::vector<llama_token> tokenize(const std::string& prompt) const
    {
        int n_tokens = llama_tokenize(vocab, prompt.c_str(), static_cast<int>(prompt.size()),
                                      nullptr, 0, false, true);
        if (n_tokens < 0)
            n_tokens = -n_tokens;

        throw_if(n_tokens == 0, "Empty tokenization result", errors::program_logic{});

        std::vector<llama_token> tokens(n_tokens);
        int written = llama_tokenize(vocab, prompt.c_str(), static_cast<int>(prompt.size()),
                                     tokens.data(), tokens.size(), false, true);

        throw_if(written != n_tokens, "Tokenization mismatch.", errors::program_logic{});
        throw_if(static_cast<std::size_t>(n_tokens) > config.n_ctx.get(),
                 "Input exceeds context window.", errors::program_logic{});

        return tokens;
    }

    llama_pos decode_prompt(const std::vector<llama_token>& tokens)
    {
        const int32_t n_batch = static_cast<int32_t>(config.n_batch.get());
        llama_pos pos = 0;

        for (std::size_t start = 0; start < tokens.size(); start += n_batch)
        {
            int32_t len = std::min(n_batch, static_cast<int32_t>(tokens.size() - start));

            llama_batch batch = llama_batch_get_one(
                const_cast<llama_token*>(tokens.data() + start), len);

            throw_if(llama_decode(ctx.get(), batch) != 0, "Initial decode failed",
                     errors::program_logic{});

            pos += len;
        }
        return pos;
    }

    std::string generate(llama_pos pos)
    {
        std::string output;
        const int max_tokens = static_cast<int>(config.max_tokens.get());

        for (int i = 0; i < max_tokens; ++i)
        {
            llama_token token = llama_sampler_sample(sampler.get(), ctx.get(), -1);
            llama_sampler_accept(sampler.get(), token);

            if (llama_vocab_is_eog(vocab, token))
                break;

            char buf[256];
            int n = llama_token_to_piece(vocab, token, buf, sizeof(buf), 0, true);
            if (n < 0)
            {
                std::vector<char> large_buf(-n);
                n = llama_token_to_piece(vocab, token, large_buf.data(), large_buf.size(), 0,
                                         true);
                throw_if(n <= 0, "Failed to convert token to piece", errors::program_logic{});
                output.append(large_buf.data(), n);
            }
            else if (n > 0)
            {
                output.append(buf, n);
            }

            llama_batch batch = llama_batch_get_one(&token, 1);
            if (llama_decode(ctx.get(), batch) != 0)
                break;
            pos++;
        }
        return output;
    }

    std::string process(const std::string& user_input)
    {
        outlined::call_guard ok;
        std::lock_guard<std::recursive_mutex> lock(model_mutex);
        ensure_model_loaded();
        reset();

        std::string prompt = build_prompt(user_input);
        auto tokens = tokenize(prompt);

        llama_pos pos = decode_prompt(tokens);
        return generate(pos);
    }

    std::vector<double> embed(const std::string& input)
    {
        outlined::call_guard ok;
        std::lock_guard<std::recursive_mutex> lock(model_mutex);
        ensure_model_loaded();
        reset();

        throw_if(llama_model_n_embd(model.get()) <= 0, "Model has no embedding dimension.",
                 errors::program_logic{});

        const llama_vocab* model_vocab = llama_model_get_vocab(model.get());

        int n_tokens = llama_tokenize(model_vocab, input.c_str(), input.length(), nullptr, 0,
                                      true, false);

        throw_if(n_tokens <= 0, "Cannot embed empty input.", errors::program_logic{});

        std::vector<llama_token> tokens(n_tokens);

        int written = llama_tokenize(model_vocab, input.c_str(), input.length(),
                                     tokens.data(), tokens.size(), true, false);

        throw_if(written != n_tokens, "Tokenization mismatch.", errors::program_logic{});

        llama_batch batch = llama_batch_get_one(tokens.data(), tokens.size());

        throw_if(llama_decode(ctx.get(), batch) != 0, "Decode failed during embedding.",
                 errors::program_logic{});

        const float* all_embeddings = llama_get_embeddings(ctx.get());

        throw_if(!all_embeddings, "Embeddings not available from model.",
                 errors::program_logic{});

        const int n_embd = llama_model_n_embd(model.get());

        std::vector<double> result(n_embd, 0.0);

        // Mean pooling.
        for (int t = 0; t < n_tokens; ++t)
        {
            const float* token_emb = all_embeddings + t * n_embd;
            for (int k = 0; k < n_embd; ++k)
            {
                result[k] += static_cast<double>(token_emb[k]);
            }
        }

        for (double& v : result)
        {
            v /= static_cast<double>(n_tokens);
        }

        // L2 normalization.
        double norm = 0.0;
        for (double v : result)
            norm += v * v;

        norm = std::sqrt(norm);

        if (norm > 1e-6)
        {
            for (double& v : result)
                v /= norm;
        }

        return result;
    }
};

} // namespace df0

namespace df0::ai::llama_cpp::outlined
{

backend::backend(const df0::ai::model_inference_config& config)
    : with_pimpl<backend>(config)
{}

backend::~backend() = default;

std::string backend::process(const std::string& input)
{
    return impl().process(input);
}

std::vector<double> backend::embed(const std::string& input)
{
    return impl().embed(input);
}

void backend::unload()
{
    impl().llama_unload();
}

} // namespace df0::ai::llama_cpp::outlined
