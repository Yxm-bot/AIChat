/**
 * @file chat_service.c
 * @brief Chat service implementation
 */

#include "chat_service.h"
#include "text_processor.h"
#include "api_storage.h"
#include "display.h"
#include <string.h>
#include <stdlib.h>
#include "esp_log.h"
#include "cJSON.h"

static const char *TAG = "CHAT_SVC";

// Chat service state
static bool g_initialized = false;
static chat_config_t g_config;
static ai_provider_t *g_provider = NULL;

// Conversation history
static ai_message_t g_history[CHAT_MAX_HISTORY];
static int g_history_count = 0;

/**
 * @brief UTF-8安全的字符串复制，确保不在多字节字符中间截断
 * @param dest 目标缓冲区
 * @param src 源字符串
 * @param max_len 目标缓冲区大小（包含结尾的\0）
 */
static void utf8_safe_strncpy(char *dest, const char *src, size_t max_len)
{
    if (!dest || !src || max_len == 0) return;

    size_t src_len = strlen(src);
    size_t copy_len = (src_len < max_len - 1) ? src_len : max_len - 1;

    // 复制数据
    memcpy(dest, src, copy_len);
    dest[copy_len] = '\0';

    // 如果没有截断，直接返回
    if (src_len <= max_len - 1) return;

    // 检查截断位置是否在UTF-8字符中间
    // 如果被截断的下一个字节(src[copy_len])是续字节(0x80-0xBF)，说明截断在字符中间
    unsigned char next_byte = (unsigned char)src[copy_len];
    if (next_byte >= 0x80 && next_byte < 0xC0) {
        // 截断在字符中间，往前回退找到字符起始并删除不完整的字符
        while (copy_len > 0) {
            unsigned char c = (unsigned char)dest[copy_len - 1];
            if (c < 0x80) {
                // ASCII字符，前一个字符是完整的，停止
                break;
            } else if (c >= 0xC0) {
                // 多字节起始，这是不完整字符的起始，删除它
                copy_len--;
                break;
            }
            // 续字节，继续往前
            copy_len--;
        }
        dest[copy_len] = '\0';
    }
}

/**
 * @brief Add message to history
 */
static void add_to_history(const char *role, const char *content)
{
    if (g_config.max_history <= 0) return;

    // If history is full, shift all messages up
    if (g_history_count >= g_config.max_history) {
        for (int i = 0; i < g_config.max_history - 1; i++) {
            memcpy(&g_history[i], &g_history[i + 1], sizeof(ai_message_t));
        }
        g_history_count = g_config.max_history - 1;
    }

    // Add new message (使用UTF-8安全复制)
    utf8_safe_strncpy(g_history[g_history_count].role, role, AI_MAX_ROLE_LENGTH);
    utf8_safe_strncpy(g_history[g_history_count].content, content, AI_MAX_MESSAGE_CONTENT);

    g_history_count++;
    ESP_LOGD(TAG, "History count: %d", g_history_count);
}

/**
 * @brief Format response for OLED display
 */
static void format_for_oled(const char *text, char *oled_text, size_t size)
{
    if (!text || !oled_text || size == 0) return;

    char lines[OLED_MAX_LINES][OLED_LINE_BUFFER_SIZE];
    int line_count = text_split_lines(text, lines, OLED_MAX_LINES);

    oled_text[0] = '\0';
    for (int i = 0; i < line_count; i++) {
        if (i > 0) strcat(oled_text, "\n");
        strncat(oled_text, lines[i], size - strlen(oled_text) - 1);
    }
}

// ============ Public API Implementation ============

esp_err_t chat_service_init(const chat_config_t *config)
{
    if (g_initialized) {
        ESP_LOGW(TAG, "Already initialized");
        return ESP_OK;
    }

    // Use default config if not provided
    if (config) {
        memcpy(&g_config, config, sizeof(chat_config_t));
    } else {
        g_config = chat_service_get_default_config();
    }

    // Validate max_history
    if (g_config.max_history > CHAT_MAX_HISTORY) {
        g_config.max_history = CHAT_MAX_HISTORY;
    }

    // Create AI provider
    g_provider = ai_provider_create(g_config.ai_type);
    if (!g_provider) {
        ESP_LOGE(TAG, "Failed to create AI provider");
        return ESP_FAIL;
    }

    // Initialize provider
    ai_config_t ai_config = ai_provider_get_default_config(g_config.ai_type);
    if (g_config.system_prompt) {
        ai_config.system_prompt = g_config.system_prompt;
    }

    esp_err_t err = ai_provider_init(g_provider, &ai_config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to init AI provider: %s", esp_err_to_name(err));
        ai_provider_destroy(g_provider);
        g_provider = NULL;
        return err;
    }

    // Clear history
    g_history_count = 0;
    memset(g_history, 0, sizeof(g_history));

    g_initialized = true;
    ESP_LOGI(TAG, "Chat service initialized (history=%d, provider=%s)",
             g_config.max_history, ai_provider_get_name(g_provider));

    return ESP_OK;
}

void chat_service_deinit(void)
{
    if (!g_initialized) return;

    if (g_provider) {
        ai_provider_destroy(g_provider);
        g_provider = NULL;
    }

    g_history_count = 0;
    g_initialized = false;

    ESP_LOGI(TAG, "Chat service deinitialized");
}

bool chat_service_is_ready(void)
{
    return g_initialized && g_provider && ai_provider_is_ready(g_provider);
}

esp_err_t chat_service_send(const char *user_input, chat_response_t *response)
{
    if (!g_initialized || !g_provider) {
        ESP_LOGE(TAG, "Service not initialized");
        if (response) {
            response->success = false;
            strcpy(response->full_response, "Error: Service not initialized");
        }
        return ESP_ERR_INVALID_STATE;
    }

    if (!user_input || strlen(user_input) == 0) {
        if (response) {
            response->success = false;
            strcpy(response->full_response, "Error: Empty input");
        }
        return ESP_ERR_INVALID_ARG;
    }

    // Initialize response
    if (response) {
        memset(response, 0, sizeof(chat_response_t));
    }

    // Show "thinking" on OLED
    if (g_config.auto_display) {
        display_two_lines("AI thinking", "...");
    }

    ESP_LOGI(TAG, "User: %s", user_input);

    // Call AI provider
    char ai_response[CHAT_MAX_RESPONSE_SIZE];
    esp_err_t err;

    if (g_config.max_history > 0 && g_history_count > 0) {
        err = ai_provider_chat_with_history(g_provider, g_history, g_history_count,
                                             user_input, ai_response, sizeof(ai_response));
    } else {
        err = ai_provider_chat(g_provider, user_input, ai_response, sizeof(ai_response));
    }

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "AI request failed: %s", esp_err_to_name(err));
        if (response) {
            response->success = false;
            strncpy(response->full_response, ai_response, sizeof(response->full_response) - 1);
        }
        if (g_config.auto_display) {
            display_two_lines("Error", ai_response);
        }
        return err;
    }

    ESP_LOGI(TAG, "AI: %s", ai_response);

    // Add to history
    if (g_config.max_history > 0) {
        add_to_history("user", user_input);
        add_to_history("assistant", ai_response);
    }

    // Fill response structure
    if (response) {
        response->success = true;
        strncpy(response->full_response, ai_response, sizeof(response->full_response) - 1);
        format_for_oled(ai_response, response->oled_text, sizeof(response->oled_text));
    }

    // Display on OLED
    if (g_config.auto_display) {
        chat_service_display_on_oled(ai_response);
    }

    return ESP_OK;
}

esp_err_t chat_service_send_simple(const char *user_input)
{
    chat_response_t response;
    return chat_service_send(user_input, &response);
}

esp_err_t chat_service_clear_history(void)
{
    g_history_count = 0;
    memset(g_history, 0, sizeof(g_history));
    ESP_LOGI(TAG, "History cleared");
    return ESP_OK;
}

int chat_service_get_history_count(void)
{
    return g_history_count;
}

esp_err_t chat_service_get_history_json(char *buffer, size_t buffer_size)
{
    if (!buffer || buffer_size == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    cJSON *root = cJSON_CreateObject();
    cJSON *history_arr = cJSON_CreateArray();

    for (int i = 0; i < g_history_count; i++) {
        cJSON *msg = cJSON_CreateObject();
        cJSON_AddStringToObject(msg, "role", g_history[i].role);
        cJSON_AddStringToObject(msg, "content", g_history[i].content);
        cJSON_AddItemToArray(history_arr, msg);
    }

    cJSON_AddItemToObject(root, "history", history_arr);
    cJSON_AddNumberToObject(root, "count", g_history_count);

    char *json_str = cJSON_PrintUnformatted(root);
    if (json_str) {
        strncpy(buffer, json_str, buffer_size - 1);
        buffer[buffer_size - 1] = '\0';
        free(json_str);
    }

    cJSON_Delete(root);
    return ESP_OK;
}

esp_err_t chat_service_set_api_key(const char *api_key)
{
    if (!api_key || strlen(api_key) == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    // Save to storage
    esp_err_t err = api_storage_save(API_KEY_QIANWEN, api_key);
    if (err != ESP_OK) {
        return err;
    }

    // Reinitialize provider with new key
    if (g_initialized && g_provider) {
        ai_config_t ai_config = ai_provider_get_default_config(g_config.ai_type);
        ai_config.api_key = api_key;
        if (g_config.system_prompt) {
            ai_config.system_prompt = g_config.system_prompt;
        }
        err = ai_provider_init(g_provider, &ai_config);
    }

    ESP_LOGI(TAG, "API key updated");
    return err;
}

bool chat_service_has_api_key(void)
{
    // With hardcoded API keys, always return true if provider is ready
    return g_provider && ai_provider_is_ready(g_provider);
}

esp_err_t chat_service_display_on_oled(const char *text)
{
    if (!text) return ESP_ERR_INVALID_ARG;

    display_clear_content();

    // Display text directly - font_draw_string_utf8 handles line wrapping
    // based on actual pixel width (128px / 12px = 10 Chinese chars per line)
    display_text(0, CONTENT_START_Y, text);

    display_redraw_status();
    display_refresh();

    return ESP_OK;
}

chat_config_t chat_service_get_default_config(void)
{
    chat_config_t config = {
        .ai_type = AI_PROVIDER_DEEPSEEK,  // Default to DeepSeek
        .system_prompt = NULL,  // Use provider default
        .max_history = CHAT_MAX_HISTORY,
        .auto_display = true,
    };
    return config;
}

// ============ Provider Switching Implementation ============

esp_err_t chat_service_switch_provider(ai_provider_type_t type)
{
    if (!g_initialized) {
        ESP_LOGE(TAG, "Service not initialized");
        return ESP_ERR_INVALID_STATE;
    }

    // Check if same provider
    if (g_config.ai_type == type && g_provider != NULL) {
        ESP_LOGI(TAG, "Already using provider: %s", ai_provider_get_name(g_provider));
        return ESP_OK;
    }

    ESP_LOGI(TAG, "Switching provider from %d to %d", g_config.ai_type, type);

    // Destroy old provider
    if (g_provider) {
        ai_provider_destroy(g_provider);
        g_provider = NULL;
    }

    // Create new provider
    g_provider = ai_provider_create(type);
    if (!g_provider) {
        ESP_LOGE(TAG, "Failed to create provider type: %d", type);
        return ESP_FAIL;
    }

    // Initialize new provider
    ai_config_t ai_config = ai_provider_get_default_config(type);
    if (g_config.system_prompt) {
        ai_config.system_prompt = g_config.system_prompt;
    }

    esp_err_t err = ai_provider_init(g_provider, &ai_config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to init provider: %s", esp_err_to_name(err));
        ai_provider_destroy(g_provider);
        g_provider = NULL;
        return err;
    }

    // Update config
    g_config.ai_type = type;

    // Clear history on provider switch
    g_history_count = 0;
    memset(g_history, 0, sizeof(g_history));

    ESP_LOGI(TAG, "Switched to provider: %s", ai_provider_get_name(g_provider));
    return ESP_OK;
}

ai_provider_type_t chat_service_get_current_provider(void)
{
    return g_config.ai_type;
}

const char* chat_service_get_provider_name(void)
{
    if (g_provider) {
        return ai_provider_get_name(g_provider);
    }
    return "Unknown";
}

// ============ Model Selection API Implementation ============

int chat_service_get_models(ai_model_info_t *models, int max_count)
{
    if (!g_provider || !models || max_count <= 0) {
        return -1;
    }
    return ai_provider_get_models(g_provider, models, max_count);
}

int chat_service_get_models_for_provider(ai_provider_type_t type, ai_model_info_t *models, int max_count)
{
    if (!models || max_count <= 0) {
        return -1;
    }

    // If requesting current provider, use existing instance
    if (g_provider && g_config.ai_type == type) {
        return ai_provider_get_models(g_provider, models, max_count);
    }

    // Create temporary provider to get models
    ai_provider_t *temp_provider = ai_provider_create(type);
    if (!temp_provider) {
        ESP_LOGE(TAG, "Failed to create temp provider for type: %d", type);
        return -1;
    }

    // Initialize with default config
    ai_config_t temp_config = ai_provider_get_default_config(type);
    esp_err_t err = ai_provider_init(temp_provider, &temp_config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to init temp provider: %s", esp_err_to_name(err));
        ai_provider_destroy(temp_provider);
        return -1;
    }

    // Get models
    int count = ai_provider_get_models(temp_provider, models, max_count);

    // Cleanup
    ai_provider_destroy(temp_provider);

    return count;
}

esp_err_t chat_service_set_model(const char *model_id)
{
    if (!g_provider || !model_id) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t err = ai_provider_set_model(g_provider, model_id);
    if (err == ESP_OK) {
        // Clear history when model changes
        g_history_count = 0;
        memset(g_history, 0, sizeof(g_history));
        ESP_LOGI(TAG, "Model changed to: %s, history cleared", model_id);
    }
    return err;
}

const char* chat_service_get_current_model(void)
{
    if (!g_provider) {
        return "unknown";
    }
    return ai_provider_get_current_model(g_provider);
}

esp_err_t chat_service_switch_provider_and_model(ai_provider_type_t provider_type, const char *model_id)
{
    // First switch provider
    esp_err_t err = chat_service_switch_provider(provider_type);
    if (err != ESP_OK) {
        return err;
    }

    // Then set model if specified
    if (model_id && strlen(model_id) > 0) {
        err = chat_service_set_model(model_id);
    }

    return err;
}
