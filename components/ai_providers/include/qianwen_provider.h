/**
 * @file qianwen_provider.h
 * @brief Alibaba Qianwen (Tongyi Qianwen) AI provider
 */

#ifndef QIANWEN_PROVIDER_H
#define QIANWEN_PROVIDER_H

#include "ai_provider.h"

#ifdef __cplusplus
extern "C" {
#endif

// Qianwen API endpoint
#define QIANWEN_API_URL "https://dashscope.aliyuncs.com/api/v1/services/aigc/text-generation/generation"

// Available models
#define QIANWEN_MODEL_TURBO   "qwen-turbo"
#define QIANWEN_MODEL_PLUS    "qwen-plus"
#define QIANWEN_MODEL_MAX     "qwen-max"

// Hardcoded API Key
#define QIANWEN_API_KEY "sk-b56632d4abcf4c9b818df298e380e633"

// Default system prompt
#define QIANWEN_DEFAULT_SYSTEM_PROMPT \
    "You are a helpful assistant. Keep responses brief (under 50 words)."

/**
 * @brief Get Qianwen provider operations
 * @return Pointer to operations structure
 */
const ai_provider_ops_t* qianwen_get_ops(void);

/**
 * @brief Get default configuration for Qianwen
 * @return Default configuration
 */
ai_config_t qianwen_get_default_config(void);

#ifdef __cplusplus
}
#endif

#endif // QIANWEN_PROVIDER_H
