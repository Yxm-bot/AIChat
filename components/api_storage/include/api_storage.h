/**
 * @file api_storage.h
 * @brief API Key storage interface using NVS
 *
 * Provides secure storage for API keys (Qianwen, OpenAI, etc.)
 */

#ifndef API_STORAGE_H
#define API_STORAGE_H

#include "esp_err.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// API key names
#define API_KEY_QIANWEN    "qianwen"
#define API_KEY_OPENAI     "openai"

/**
 * @brief Initialize API storage
 * @return ESP_OK on success
 */
esp_err_t api_storage_init(void);

/**
 * @brief Save an API key to NVS
 * @param key_name Key identifier (e.g., API_KEY_QIANWEN)
 * @param key_value The API key value
 * @return ESP_OK on success
 */
esp_err_t api_storage_save(const char *key_name, const char *key_value);

/**
 * @brief Load an API key from NVS
 * @param key_name Key identifier (e.g., API_KEY_QIANWEN)
 * @return Allocated string with key value (caller must free), or NULL if not found
 */
char* api_storage_load(const char *key_name);

/**
 * @brief Delete an API key from NVS
 * @param key_name Key identifier
 * @return ESP_OK on success
 */
esp_err_t api_storage_delete(const char *key_name);

/**
 * @brief Check if an API key exists
 * @param key_name Key identifier
 * @return true if key exists
 */
bool api_storage_exists(const char *key_name);

#ifdef __cplusplus
}
#endif

#endif // API_STORAGE_H
