/**
 * @file deepseek_provider.h
 * @brief DeepSeek AI provider (国内直连，OpenAI兼容格式)
 */

#ifndef DEEPSEEK_PROVIDER_H
#define DEEPSEEK_PROVIDER_H

#include "ai_provider.h"

#ifdef __cplusplus
extern "C" {
#endif

// DeepSeek API endpoint (国内直连)
#define DEEPSEEK_API_URL "https://api.deepseek.com/v1/chat/completions"

// Available models
#define DEEPSEEK_MODEL_CHAT   "deepseek-chat"
#define DEEPSEEK_MODEL_CODER  "deepseek-coder"

// Hardcoded API Key
#define DEEPSEEK_API_KEY "sk-8d9e3b11505b469096340181dacb6040"

// Default system prompt
#define DEEPSEEK_DEFAULT_SYSTEM_PROMPT \
    "You are a helpful assistant. Keep responses brief (under 50 words). Respond in the same language as the user."

/**
 * @brief Get DeepSeek provider operations
 * @return Pointer to operations structure
 */
const ai_provider_ops_t* deepseek_get_ops(void);

/**
 * @brief Get default configuration for DeepSeek
 * @return Default configuration
 */
ai_config_t deepseek_get_default_config(void);

#ifdef __cplusplus
}
#endif

#endif // DEEPSEEK_PROVIDER_H
