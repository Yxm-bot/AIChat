/**
 * @file ai_provider.h
 * @brief Abstract interface for AI providers (Qianwen, OpenAI, etc.)
 *
 * This interface allows switching between different AI providers
 * without changing the application code.
 */

#ifndef AI_PROVIDER_H
#define AI_PROVIDER_H

#include "esp_err.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// Maximum sizes
#define AI_MAX_MESSAGE_CONTENT  1024  // 增大以支持更长的中文回复
#define AI_MAX_ROLE_LENGTH      16
#define AI_MAX_HISTORY          10
#define AI_MAX_RESPONSE_SIZE    2048
#define AI_MAX_MODELS           10
#define AI_MAX_MODEL_ID_LEN     32
#define AI_MAX_MODEL_NAME_LEN   48

/**
 * @brief AI provider types
 */
typedef enum {
    AI_PROVIDER_QIANWEN,     // Alibaba Qianwen (Tongyi Qianwen)
    AI_PROVIDER_OPENAI,      // OpenAI (future)
    AI_PROVIDER_DEEPSEEK,    // DeepSeek (国内直连)
    AI_PROVIDER_MAX
} ai_provider_type_t;

/**
 * @brief AI provider configuration
 */
typedef struct {
    const char *api_key;        // API key for authentication
    const char *model;          // Model name (e.g., "qwen-turbo")
    const char *system_prompt;  // System prompt for the AI
    int timeout_ms;             // Request timeout in milliseconds
    int max_tokens;             // Maximum tokens in response
} ai_config_t;

/**
 * @brief AI model info structure (for model selection)
 */
typedef struct {
    char id[AI_MAX_MODEL_ID_LEN];       // Model ID, e.g., "qwen-max"
    char name[AI_MAX_MODEL_NAME_LEN];   // Display name, e.g., "通义千问-Max"
} ai_model_info_t;

/**
 * @brief AI message structure (for conversation history)
 */
typedef struct {
    char role[AI_MAX_ROLE_LENGTH];          // "system", "user", or "assistant"
    char content[AI_MAX_MESSAGE_CONTENT];   // Message content
} ai_message_t;

/**
 * @brief AI response callback (for streaming)
 */
typedef void (*ai_response_callback_t)(const char *chunk, bool is_final, void *user_data);

/**
 * @brief AI provider operations interface
 */
typedef struct {
    /**
     * @brief Initialize the provider
     * @param config Provider configuration
     * @return ESP_OK on success
     */
    esp_err_t (*init)(const ai_config_t *config);

    /**
     * @brief Single-turn chat (no history)
     * @param input User input text
     * @param output Buffer for AI response
     * @param output_size Size of output buffer
     * @return ESP_OK on success
     */
    esp_err_t (*chat)(const char *input, char *output, size_t output_size);

    /**
     * @brief Multi-turn chat with history
     * @param history Array of previous messages
     * @param history_count Number of messages in history
     * @param input Current user input
     * @param output Buffer for AI response
     * @param output_size Size of output buffer
     * @return ESP_OK on success
     */
    esp_err_t (*chat_with_history)(const ai_message_t *history, int history_count,
                                    const char *input, char *output, size_t output_size);

    /**
     * @brief Deinitialize the provider
     */
    void (*deinit)(void);

    /**
     * @brief Get provider name
     * @return Provider name string
     */
    const char* (*get_name)(void);

    /**
     * @brief Check if provider is ready
     * @return true if initialized and ready
     */
    bool (*is_ready)(void);

    /**
     * @brief Get available models for this provider
     * @param models Array to fill with model info
     * @param max_count Maximum number of models to return
     * @return Number of models returned, or negative on error
     */
    int (*get_models)(ai_model_info_t *models, int max_count);

    /**
     * @brief Set current model
     * @param model_id Model ID to use
     * @return ESP_OK on success
     */
    esp_err_t (*set_model)(const char *model_id);

    /**
     * @brief Get current model ID
     * @return Current model ID string
     */
    const char* (*get_current_model)(void);
} ai_provider_ops_t;

/**
 * @brief AI provider handle
 */
typedef struct {
    const ai_provider_ops_t *ops;
    ai_provider_type_t type;
    void *ctx;  // Private context
} ai_provider_t;

// ============ Public API Functions ============

/**
 * @brief Create an AI provider
 * @param type Provider type
 * @return Provider handle, or NULL on error
 */
ai_provider_t* ai_provider_create(ai_provider_type_t type);

/**
 * @brief Initialize the provider with configuration
 * @param provider Provider handle
 * @param config Configuration
 * @return ESP_OK on success
 */
esp_err_t ai_provider_init(ai_provider_t *provider, const ai_config_t *config);

/**
 * @brief Send a chat message
 * @param provider Provider handle
 * @param input User input
 * @param output Response buffer
 * @param output_size Buffer size
 * @return ESP_OK on success
 */
esp_err_t ai_provider_chat(ai_provider_t *provider, const char *input,
                            char *output, size_t output_size);

/**
 * @brief Send a chat message with conversation history
 * @param provider Provider handle
 * @param history Previous messages
 * @param history_count Number of messages
 * @param input Current input
 * @param output Response buffer
 * @param output_size Buffer size
 * @return ESP_OK on success
 */
esp_err_t ai_provider_chat_with_history(ai_provider_t *provider,
                                         const ai_message_t *history, int history_count,
                                         const char *input, char *output, size_t output_size);

/**
 * @brief Destroy the provider
 * @param provider Provider handle
 */
void ai_provider_destroy(ai_provider_t *provider);

/**
 * @brief Get provider name
 * @param provider Provider handle
 * @return Provider name
 */
const char* ai_provider_get_name(ai_provider_t *provider);

/**
 * @brief Check if provider is ready
 * @param provider Provider handle
 * @return true if ready
 */
bool ai_provider_is_ready(ai_provider_t *provider);

// ============ Default Configuration ============

/**
 * @brief Get default configuration for a provider type
 * @param type Provider type
 * @return Default configuration (api_key will be NULL)
 */
ai_config_t ai_provider_get_default_config(ai_provider_type_t type);

// ============ Model Selection API ============

/**
 * @brief Get available models for a provider
 * @param provider Provider handle
 * @param models Array to fill with model info
 * @param max_count Maximum number of models
 * @return Number of models returned, or negative on error
 */
int ai_provider_get_models(ai_provider_t *provider, ai_model_info_t *models, int max_count);

/**
 * @brief Set current model for a provider
 * @param provider Provider handle
 * @param model_id Model ID to use
 * @return ESP_OK on success
 */
esp_err_t ai_provider_set_model(ai_provider_t *provider, const char *model_id);

/**
 * @brief Get current model ID
 * @param provider Provider handle
 * @return Current model ID string
 */
const char* ai_provider_get_current_model(ai_provider_t *provider);

#ifdef __cplusplus
}
#endif

#endif // AI_PROVIDER_H
