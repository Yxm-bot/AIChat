/**
 * @file oled_output.c
 * @brief OLED output adapter implementation
 */

#include "output_interface.h"
#include "text_processor.h"
#include "display.h"
#include <string.h>
#include "esp_log.h"

static const char *TAG = "OLED_OUT";

// ============ OLED Output Operations ============

static esp_err_t oled_init(void *config)
{
    // Display should already be initialized
    ESP_LOGI(TAG, "OLED output adapter initialized");
    return ESP_OK;
}

static esp_err_t oled_output(const char *text, const output_options_t *opts)
{
    if (!text) return ESP_ERR_INVALID_ARG;

    // Clear content area if requested
    if (opts && opts->clear_before) {
        display_clear_content();
    }

    // Display text directly - font_draw_string_utf8 handles line wrapping
    // based on actual pixel width (128px / 12px = 10 Chinese chars per line)
    display_text(0, CONTENT_START_Y, text);

    display_redraw_status();
    display_refresh();

    ESP_LOGD(TAG, "Displayed text: %.20s...", text);
    return ESP_OK;
}

static esp_err_t oled_output_stream(const char *chunk, bool is_final)
{
    // OLED doesn't support streaming well, just display when final
    if (is_final) {
        output_options_t opts = {.clear_before = true};
        return oled_output(chunk, &opts);
    }
    return ESP_OK;
}

static esp_err_t oled_clear(void)
{
    display_clear_content();
    display_refresh();
    return ESP_OK;
}

static void oled_deinit(void)
{
    ESP_LOGI(TAG, "OLED output adapter deinitialized");
}

static const char* oled_get_name(void)
{
    return "OLED";
}

// Operations table
static const output_adapter_ops_t oled_ops = {
    .init = oled_init,
    .output = oled_output,
    .output_stream = oled_output_stream,
    .clear = oled_clear,
    .deinit = oled_deinit,
    .get_name = oled_get_name,
};

// ============ Factory Functions ============

output_adapter_t* output_adapter_create(output_type_t type)
{
    output_adapter_t *adapter = (output_adapter_t*)calloc(1, sizeof(output_adapter_t));
    if (!adapter) return NULL;

    switch (type) {
        case OUTPUT_TYPE_OLED:
            adapter->ops = &oled_ops;
            break;

        case OUTPUT_TYPE_WEB:
        case OUTPUT_TYPE_TTS:
            // Not implemented yet
            ESP_LOGW(TAG, "Output type %d not implemented", type);
            free(adapter);
            return NULL;

        default:
            free(adapter);
            return NULL;
    }

    if (adapter->ops && adapter->ops->init) {
        adapter->ops->init(NULL);
    }

    return adapter;
}

void output_adapter_destroy(output_adapter_t *adapter)
{
    if (!adapter) return;

    if (adapter->ops && adapter->ops->deinit) {
        adapter->ops->deinit();
    }

    free(adapter);
}

esp_err_t output_adapter_output(output_adapter_t *adapter, const char *text,
                                 const output_options_t *opts)
{
    if (!adapter || !adapter->ops || !adapter->ops->output) {
        return ESP_ERR_INVALID_ARG;
    }
    return adapter->ops->output(text, opts);
}

esp_err_t output_adapter_clear(output_adapter_t *adapter)
{
    if (!adapter || !adapter->ops || !adapter->ops->clear) {
        return ESP_ERR_INVALID_ARG;
    }
    return adapter->ops->clear();
}

const char* output_adapter_get_name(output_adapter_t *adapter)
{
    if (!adapter || !adapter->ops || !adapter->ops->get_name) {
        return "Unknown";
    }
    return adapter->ops->get_name();
}
