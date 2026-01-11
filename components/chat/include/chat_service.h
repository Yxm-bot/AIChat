/**
 * @file chat_service.h
 * @brief Chat service interface - coordinates AI provider and outputs
 */

#ifndef CHAT_SERVICE_H
#define CHAT_SERVICE_H

#include "esp_err.h"
#include "ai_provider.h"
#include "output_interface.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// Chat service limits
#define CHAT_MAX_HISTORY       10
#define CHAT_MAX_OUTPUTS       3
#define CHAT_MAX_INPUT_SIZE    256
#define CHAT_MAX_RESPONSE_SIZE 1024

/**
 * @brief Chat service configuration
 */
typedef struct {
    ai_provider_type_t ai_type;      // AI provider type
    const char *system_prompt;        // Custom system prompt (optional)
    int max_history;                  // Max history entries (0 = no history)
    bool auto_display;                // Auto display response on outputs
} chat_config_t;

/**
 * @brief Chat response structure
 */
typedef struct {
    char full_response[CHAT_MAX_RESPONSE_SIZE];  // Full AI response
    char oled_text[68];                           // Formatted for OLED (4 lines x 16 chars + newlines)
    bool success;                                 // Success flag
    int tokens_used;                              // Tokens used (if available)
} chat_response_t;

// ============ Public API Functions ============

/**
 * @brief Initialize chat service
 * @param config Service configuration (can be NULL for defaults)
 * @return ESP_OK on success
 */
esp_err_t chat_service_init(const chat_config_t *config);

/**
 * @brief Deinitialize chat service
 */
void chat_service_deinit(void);

/**
 * @brief Check if chat service is ready
 * @return true if initialized and AI provider ready
 */
bool chat_service_is_ready(void);

/**
 * @brief Send a message and get response
 * @param user_input User's message
 * @param response Response structure to fill
 * @return ESP_OK on success
 */
esp_err_t chat_service_send(const char *user_input, chat_response_t *response);

/**
 * @brief Send a message (simplified, auto displays on OLED)
 * @param user_input User's message
 * @return ESP_OK on success
 */
esp_err_t chat_service_send_simple(const char *user_input);

/**
 * @brief Clear conversation history
 * @return ESP_OK on success
 */
esp_err_t chat_service_clear_history(void);

/**
 * @brief Get conversation history count
 * @return Number of messages in history
 */
int chat_service_get_history_count(void);

/**
 * @brief Get conversation history as JSON
 * @param buffer Output buffer
 * @param buffer_size Buffer size
 * @return ESP_OK on success
 */
esp_err_t chat_service_get_history_json(char *buffer, size_t buffer_size);

/**
 * @brief Set API key for current provider
 * @param api_key API key string
 * @return ESP_OK on success
 */
esp_err_t chat_service_set_api_key(const char *api_key);

/**
 * @brief Check if API key is configured
 * @return true if API key exists
 */
bool chat_service_has_api_key(void);

/**
 * @brief Display text on OLED (formatted)
 * @param text Text to display
 * @return ESP_OK on success
 */
esp_err_t chat_service_display_on_oled(const char *text);

/**
 * @brief Get default configuration
 * @return Default configuration
 */
chat_config_t chat_service_get_default_config(void);

// ============ Provider Switching API ============

/**
 * @brief Switch to a different AI provider
 * @param type New provider type
 * @return ESP_OK on success
 * @note This will clear conversation history
 */
esp_err_t chat_service_switch_provider(ai_provider_type_t type);

/**
 * @brief Get current AI provider type
 * @return Current provider type
 */
ai_provider_type_t chat_service_get_current_provider(void);

/**
 * @brief Get current AI provider name
 * @return Provider name string
 */
const char* chat_service_get_provider_name(void);

// ============ Model Selection API ============

/**
 * @brief Get available models for current provider
 * @param models Array to fill with model info
 * @param max_count Maximum number of models
 * @return Number of models returned
 */
int chat_service_get_models(ai_model_info_t *models, int max_count);

/**
 * @brief Get available models for specified provider type
 * @param type Provider type to query
 * @param models Array to fill with model info
 * @param max_count Maximum number of models
 * @return Number of models returned, -1 on error
 */
int chat_service_get_models_for_provider(ai_provider_type_t type, ai_model_info_t *models, int max_count);

/**
 * @brief Set model for current provider
 * @param model_id Model ID to use
 * @return ESP_OK on success
 */
esp_err_t chat_service_set_model(const char *model_id);

/**
 * @brief Get current model ID
 * @return Current model ID string
 */
const char* chat_service_get_current_model(void);

/**
 * @brief Switch provider and model together
 * @param provider_type Provider type
 * @param model_id Model ID (can be NULL to use default)
 * @return ESP_OK on success
 * @note This will clear conversation history
 */
esp_err_t chat_service_switch_provider_and_model(ai_provider_type_t provider_type, const char *model_id);

#ifdef __cplusplus
}
#endif

#endif // CHAT_SERVICE_H
