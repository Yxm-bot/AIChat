/**
 * @file output_interface.h
 * @brief Output adapter interface for chat responses
 *
 * Provides abstraction for different output methods (OLED, TTS, etc.)
 */

#ifndef OUTPUT_INTERFACE_H
#define OUTPUT_INTERFACE_H

#include "esp_err.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Output type enumeration
 */
typedef enum {
    OUTPUT_TYPE_OLED,    // OLED display output
    OUTPUT_TYPE_WEB,     // Web response output
    OUTPUT_TYPE_TTS,     // Text-to-speech (future)
    OUTPUT_TYPE_MAX
} output_type_t;

/**
 * @brief Output options
 */
typedef struct {
    bool clear_before;      // Clear output before writing
    bool scroll_enabled;    // Enable scrolling for long text
    int scroll_delay_ms;    // Delay between scroll steps
} output_options_t;

/**
 * @brief Output adapter operations (virtual function table)
 */
typedef struct {
    /**
     * @brief Initialize the output adapter
     * @param config Optional configuration (type depends on adapter)
     * @return ESP_OK on success
     */
    esp_err_t (*init)(void *config);

    /**
     * @brief Output text
     * @param text Text to output
     * @param opts Output options (can be NULL for defaults)
     * @return ESP_OK on success
     */
    esp_err_t (*output)(const char *text, const output_options_t *opts);

    /**
     * @brief Output text in streaming mode (for real-time updates)
     * @param chunk Text chunk to output
     * @param is_final True if this is the final chunk
     * @return ESP_OK on success
     */
    esp_err_t (*output_stream)(const char *chunk, bool is_final);

    /**
     * @brief Clear the output
     * @return ESP_OK on success
     */
    esp_err_t (*clear)(void);

    /**
     * @brief Deinitialize the output adapter
     */
    void (*deinit)(void);

    /**
     * @brief Get adapter name
     * @return Adapter name string
     */
    const char* (*get_name)(void);
} output_adapter_ops_t;

/**
 * @brief Output adapter handle
 */
typedef struct {
    const output_adapter_ops_t *ops;
    void *ctx;  // Private context data
} output_adapter_t;

// ============ Public API Functions ============

/**
 * @brief Create an output adapter
 * @param type Output type
 * @return Adapter handle, or NULL on error
 */
output_adapter_t* output_adapter_create(output_type_t type);

/**
 * @brief Destroy an output adapter
 * @param adapter Adapter to destroy
 */
void output_adapter_destroy(output_adapter_t *adapter);

/**
 * @brief Output text through adapter
 * @param adapter Output adapter
 * @param text Text to output
 * @param opts Options (can be NULL)
 * @return ESP_OK on success
 */
esp_err_t output_adapter_output(output_adapter_t *adapter, const char *text,
                                 const output_options_t *opts);

/**
 * @brief Clear adapter output
 * @param adapter Output adapter
 * @return ESP_OK on success
 */
esp_err_t output_adapter_clear(output_adapter_t *adapter);

/**
 * @brief Get adapter name
 * @param adapter Output adapter
 * @return Adapter name
 */
const char* output_adapter_get_name(output_adapter_t *adapter);

#ifdef __cplusplus
}
#endif

#endif // OUTPUT_INTERFACE_H
