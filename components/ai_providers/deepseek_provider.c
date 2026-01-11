/**
 * @file deepseek_provider.c
 * @brief DeepSeek AI provider implementation (OpenAI compatible format)
 */

#include "deepseek_provider.h"
#include <string.h>
#include <stdlib.h>
#include <time.h>
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_tls.h"
#include "esp_crt_bundle.h"
#include "cJSON.h"

static const char *TAG = "DEEPSEEK";

// Response buffer for HTTP data
#define RESPONSE_BUFFER_SIZE 4096
static char response_buffer[RESPONSE_BUFFER_SIZE];
static int response_len = 0;

// Provider state
static bool g_initialized = false;
static ai_config_t g_config;
static const char *g_api_key = DEEPSEEK_API_KEY;  // Use hardcoded key
static char g_current_model[AI_MAX_MODEL_ID_LEN] = "deepseek-reasoner";  // Default model (R1)

// DeepSeek Models API URL
#define DEEPSEEK_MODELS_API_URL "https://api.deepseek.com/models"

// Cached model list (fetched from API)
static ai_model_info_t g_cached_models[AI_MAX_MODELS];
static int g_cached_model_count = 0;
static bool g_models_fetched = false;

/**
 * @brief HTTP event handler
 */
static esp_err_t http_event_handler(esp_http_client_event_t *evt)
{
    switch (evt->event_id) {
        case HTTP_EVENT_ON_DATA:
            // Handle both chunked and non-chunked responses
            if (response_len + evt->data_len < RESPONSE_BUFFER_SIZE - 1) {
                memcpy(response_buffer + response_len, evt->data, evt->data_len);
                response_len += evt->data_len;
                response_buffer[response_len] = '\0';
            } else {
                ESP_LOGW(TAG, "Response buffer overflow, truncating");
            }
            break;
        case HTTP_EVENT_ERROR:
            ESP_LOGE(TAG, "HTTP error occurred");
            break;
        default:
            break;
    }
    return ESP_OK;
}

/**
 * @brief Build JSON request body for DeepSeek API (OpenAI compatible format)
 */
static char* build_request_body(const ai_message_t *history, int history_count,
                                 const char *user_input)
{
    cJSON *root = cJSON_CreateObject();
    if (!root) return NULL;

    // Add model (use current model)
    cJSON_AddStringToObject(root, "model", g_current_model);

    // Create messages array (OpenAI format - different from Qianwen)
    cJSON *messages = cJSON_CreateArray();

    // Add system message with dynamic time
    cJSON *system_msg = cJSON_CreateObject();
    cJSON_AddStringToObject(system_msg, "role", "system");

    // 动态获取当前时间并拼接到 System Prompt
    char system_prompt_with_time[512];
    time_t now = time(NULL);
    struct tm *t = localtime(&now);

    // 星期映射
    const char *weekdays[] = {"日", "一", "二", "三", "四", "五", "六"};

    snprintf(system_prompt_with_time, sizeof(system_prompt_with_time),
        "你是一个智能语音助手。当前时间：%d年%d月%d日 星期%s %02d:%02d。"
        "请用中文简洁回答，控制在100字以内。",
        t->tm_year + 1900, t->tm_mon + 1, t->tm_mday,
        weekdays[t->tm_wday], t->tm_hour, t->tm_min);

    cJSON_AddStringToObject(system_msg, "content", system_prompt_with_time);
    cJSON_AddItemToArray(messages, system_msg);

    // Add history messages
    for (int i = 0; i < history_count; i++) {
        cJSON *msg = cJSON_CreateObject();
        cJSON_AddStringToObject(msg, "role", history[i].role);
        cJSON_AddStringToObject(msg, "content", history[i].content);
        cJSON_AddItemToArray(messages, msg);
    }

    // Add current user message
    cJSON *user_msg = cJSON_CreateObject();
    cJSON_AddStringToObject(user_msg, "role", "user");
    cJSON_AddStringToObject(user_msg, "content", user_input);
    cJSON_AddItemToArray(messages, user_msg);

    // Add messages to root (OpenAI format: messages at root level)
    cJSON_AddItemToObject(root, "messages", messages);

    // Add parameters
    if (g_config.max_tokens > 0) {
        cJSON_AddNumberToObject(root, "max_tokens", g_config.max_tokens);
    }
    cJSON_AddNumberToObject(root, "temperature", 0.7);

    char *body = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);

    return body;
}

/**
 * @brief Parse response from DeepSeek API (OpenAI compatible format)
 */
static esp_err_t parse_response(const char *response_json, char *output, size_t output_size)
{
    cJSON *root = cJSON_Parse(response_json);
    if (!root) {
        ESP_LOGE(TAG, "Failed to parse JSON response");
        return ESP_ERR_INVALID_RESPONSE;
    }

    // Check for error
    cJSON *error = cJSON_GetObjectItem(root, "error");
    if (error) {
        cJSON *message = cJSON_GetObjectItem(error, "message");
        ESP_LOGE(TAG, "API Error: %s", message ? message->valuestring : "Unknown");
        snprintf(output, output_size, "API Error: %s",
                 message ? message->valuestring : "Unknown");
        cJSON_Delete(root);
        return ESP_ERR_INVALID_RESPONSE;
    }

    // Parse successful response (OpenAI format)
    // Response format: {"choices":[{"message":{"role":"assistant","content":"..."}}]}
    cJSON *choices = cJSON_GetObjectItem(root, "choices");
    if (!choices || !cJSON_IsArray(choices) || cJSON_GetArraySize(choices) == 0) {
        ESP_LOGE(TAG, "No 'choices' array in response");
        cJSON_Delete(root);
        return ESP_ERR_INVALID_RESPONSE;
    }

    cJSON *choice = cJSON_GetArrayItem(choices, 0);
    cJSON *message = cJSON_GetObjectItem(choice, "message");
    if (!message) {
        ESP_LOGE(TAG, "No 'message' in choice");
        cJSON_Delete(root);
        return ESP_ERR_INVALID_RESPONSE;
    }

    // 获取 content 字段
    cJSON *content = cJSON_GetObjectItem(message, "content");
    // 获取 reasoning_content 字段 (R1模型特有)
    cJSON *reasoning = cJSON_GetObjectItem(message, "reasoning_content");

    // 确定使用哪个字段作为回复
    const char *reply = NULL;

    // 优先使用 content（如果存在且不为空）
    if (content && cJSON_IsString(content) && strlen(content->valuestring) > 0) {
        reply = content->valuestring;
    }
    // 如果 content 为空，尝试使用 reasoning_content
    else if (reasoning && cJSON_IsString(reasoning) && strlen(reasoning->valuestring) > 0) {
        reply = reasoning->valuestring;
        ESP_LOGI(TAG, "Using reasoning_content (R1 model)");
    }

    // 如果两者都没有有效内容，报错
    if (!reply) {
        ESP_LOGE(TAG, "No valid content in response");
        cJSON_Delete(root);
        return ESP_ERR_INVALID_RESPONSE;
    }

    strncpy(output, reply, output_size - 1);
    output[output_size - 1] = '\0';

    // Log usage info
    cJSON *usage = cJSON_GetObjectItem(root, "usage");
    if (usage) {
        cJSON *prompt_tokens = cJSON_GetObjectItem(usage, "prompt_tokens");
        cJSON *completion_tokens = cJSON_GetObjectItem(usage, "completion_tokens");
        ESP_LOGI(TAG, "Usage: prompt=%d, completion=%d tokens",
                 prompt_tokens ? prompt_tokens->valueint : 0,
                 completion_tokens ? completion_tokens->valueint : 0);
    }

    cJSON_Delete(root);
    return ESP_OK;
}

/**
 * @brief Send HTTP POST request to DeepSeek API
 */
static esp_err_t send_request(const char *request_body, char *output, size_t output_size)
{
    if (!g_api_key || strlen(g_api_key) == 0) {
        ESP_LOGE(TAG, "API key not set");
        snprintf(output, output_size, "Error: API key not configured");
        return ESP_ERR_INVALID_STATE;
    }

    // Reset response buffer
    response_len = 0;
    memset(response_buffer, 0, sizeof(response_buffer));

    // Build authorization header
    char auth_header[256];
    snprintf(auth_header, sizeof(auth_header), "Bearer %s", g_api_key);

    // Configure HTTP client
    esp_http_client_config_t config = {
        .url = DEEPSEEK_API_URL,
        .event_handler = http_event_handler,
        .timeout_ms = g_config.timeout_ms > 0 ? g_config.timeout_ms : 30000,
        .method = HTTP_METHOD_POST,
        .transport_type = HTTP_TRANSPORT_OVER_SSL,
        .crt_bundle_attach = esp_crt_bundle_attach,
    };

    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (!client) {
        ESP_LOGE(TAG, "Failed to init HTTP client");
        snprintf(output, output_size, "Error: HTTP client init failed");
        return ESP_ERR_NO_MEM;
    }

    // Set headers
    esp_http_client_set_header(client, "Content-Type", "application/json");
    esp_http_client_set_header(client, "Authorization", auth_header);

    // Set POST data
    esp_http_client_set_post_field(client, request_body, strlen(request_body));

    ESP_LOGI(TAG, "Sending request to DeepSeek API...");
    ESP_LOGD(TAG, "Request body: %s", request_body);

    // Perform request
    esp_err_t err = esp_http_client_perform(client);

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "HTTP request failed: %s", esp_err_to_name(err));
        snprintf(output, output_size, "Error: %s", esp_err_to_name(err));
        esp_http_client_cleanup(client);
        return err;
    }

    int status_code = esp_http_client_get_status_code(client);
    ESP_LOGI(TAG, "HTTP Status: %d, Response length: %d", status_code, response_len);

    if (status_code != 200) {
        ESP_LOGE(TAG, "HTTP error: %d", status_code);
        ESP_LOGE(TAG, "Response: %s", response_buffer);
        snprintf(output, output_size, "HTTP Error: %d", status_code);
        esp_http_client_cleanup(client);
        return ESP_ERR_HTTP_BASE + status_code;
    }

    ESP_LOGD(TAG, "Response: %s", response_buffer);

    // Parse response
    err = parse_response(response_buffer, output, output_size);

    esp_http_client_cleanup(client);
    return err;
}

// ============ Provider Interface Implementation ============

// Forward declaration
static esp_err_t deepseek_chat_with_history(const ai_message_t *history, int history_count,
                                             const char *input, char *output, size_t output_size);

static esp_err_t deepseek_init(const ai_config_t *config)
{
    if (!config) {
        return ESP_ERR_INVALID_ARG;
    }

    // Copy configuration
    memcpy(&g_config, config, sizeof(ai_config_t));

    // Use hardcoded API key (ignore config->api_key)
    g_api_key = DEEPSEEK_API_KEY;

    ESP_LOGI(TAG, "Using hardcoded API key (length=%d)", strlen(g_api_key));

    g_initialized = true;
    ESP_LOGI(TAG, "DeepSeek provider initialized, model=%s",
             g_config.model ? g_config.model : DEEPSEEK_MODEL_CHAT);

    return ESP_OK;
}

static esp_err_t deepseek_chat(const char *input, char *output, size_t output_size)
{
    return deepseek_chat_with_history(NULL, 0, input, output, output_size);
}

static esp_err_t deepseek_chat_with_history(const ai_message_t *history, int history_count,
                                             const char *input, char *output, size_t output_size)
{
    if (!g_initialized) {
        snprintf(output, output_size, "Error: Provider not initialized");
        return ESP_ERR_INVALID_STATE;
    }

    if (!input || !output || output_size == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    // Build request body
    char *request_body = build_request_body(history, history_count, input);
    if (!request_body) {
        snprintf(output, output_size, "Error: Failed to build request");
        return ESP_ERR_NO_MEM;
    }

    // Send request
    esp_err_t err = send_request(request_body, output, output_size);
    free(request_body);

    return err;
}

static void deepseek_deinit(void)
{
    g_initialized = false;
    ESP_LOGI(TAG, "DeepSeek provider deinitialized");
}

static const char* deepseek_get_name(void)
{
    return "DeepSeek";
}

static bool deepseek_is_ready(void)
{
    return g_initialized && g_api_key && strlen(g_api_key) > 0;
}

/**
 * @brief Fetch models from DeepSeek API
 */
static int deepseek_fetch_models_from_api(void)
{
    if (!g_api_key || strlen(g_api_key) == 0) {
        ESP_LOGE(TAG, "API key not set for fetching models");
        return -1;
    }

    // Reset response buffer
    response_len = 0;
    memset(response_buffer, 0, sizeof(response_buffer));

    // Build authorization header
    char auth_header[256];
    snprintf(auth_header, sizeof(auth_header), "Bearer %s", g_api_key);

    // Configure HTTP client for GET request
    esp_http_client_config_t config = {
        .url = DEEPSEEK_MODELS_API_URL,
        .event_handler = http_event_handler,
        .timeout_ms = 10000,
        .method = HTTP_METHOD_GET,
        .transport_type = HTTP_TRANSPORT_OVER_SSL,
        .crt_bundle_attach = esp_crt_bundle_attach,
    };

    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (!client) {
        ESP_LOGE(TAG, "Failed to init HTTP client for models API");
        return -1;
    }

    esp_http_client_set_header(client, "Authorization", auth_header);

    ESP_LOGI(TAG, "Fetching models from DeepSeek API...");
    esp_err_t err = esp_http_client_perform(client);

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to fetch models: %s", esp_err_to_name(err));
        esp_http_client_cleanup(client);
        return -1;
    }

    int status_code = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);

    if (status_code != 200) {
        ESP_LOGE(TAG, "Models API returned status: %d", status_code);
        return -1;
    }

    // Parse response: {"object":"list","data":[{"id":"deepseek-chat",...},{"id":"deepseek-reasoner",...}]}
    cJSON *root = cJSON_Parse(response_buffer);
    if (!root) {
        ESP_LOGE(TAG, "Failed to parse models JSON");
        return -1;
    }

    cJSON *data = cJSON_GetObjectItem(root, "data");
    if (!data || !cJSON_IsArray(data)) {
        ESP_LOGE(TAG, "No 'data' array in models response");
        cJSON_Delete(root);
        return -1;
    }

    g_cached_model_count = 0;
    int array_size = cJSON_GetArraySize(data);

    for (int i = 0; i < array_size && g_cached_model_count < AI_MAX_MODELS; i++) {
        cJSON *model = cJSON_GetArrayItem(data, i);
        cJSON *id = cJSON_GetObjectItem(model, "id");

        if (id && cJSON_IsString(id)) {
            strncpy(g_cached_models[g_cached_model_count].id, id->valuestring, AI_MAX_MODEL_ID_LEN - 1);
            g_cached_models[g_cached_model_count].id[AI_MAX_MODEL_ID_LEN - 1] = '\0';

            // Generate display name from ID
            if (strcmp(id->valuestring, "deepseek-chat") == 0) {
                strncpy(g_cached_models[g_cached_model_count].name, "DeepSeek Chat", AI_MAX_MODEL_NAME_LEN - 1);
            } else if (strcmp(id->valuestring, "deepseek-reasoner") == 0) {
                strncpy(g_cached_models[g_cached_model_count].name, "DeepSeek Reasoner (R1)", AI_MAX_MODEL_NAME_LEN - 1);
            } else {
                strncpy(g_cached_models[g_cached_model_count].name, id->valuestring, AI_MAX_MODEL_NAME_LEN - 1);
            }
            g_cached_models[g_cached_model_count].name[AI_MAX_MODEL_NAME_LEN - 1] = '\0';

            g_cached_model_count++;
            ESP_LOGI(TAG, "Found model: %s", id->valuestring);
        }
    }

    cJSON_Delete(root);
    g_models_fetched = true;

    ESP_LOGI(TAG, "Fetched %d models from API", g_cached_model_count);
    return g_cached_model_count;
}

static int deepseek_get_models(ai_model_info_t *models, int max_count)
{
    if (!models || max_count <= 0) {
        return -1;
    }

    // Fetch from API if not cached
    if (!g_models_fetched) {
        deepseek_fetch_models_from_api();
    }

    // If still no models, return fallback
    if (g_cached_model_count == 0) {
        // Fallback to hardcoded models
        strncpy(models[0].id, "deepseek-chat", AI_MAX_MODEL_ID_LEN - 1);
        strncpy(models[0].name, "DeepSeek Chat", AI_MAX_MODEL_NAME_LEN - 1);
        strncpy(models[1].id, "deepseek-reasoner", AI_MAX_MODEL_ID_LEN - 1);
        strncpy(models[1].name, "DeepSeek Reasoner (R1)", AI_MAX_MODEL_NAME_LEN - 1);
        return 2;
    }

    int count = (max_count < g_cached_model_count) ? max_count : g_cached_model_count;
    memcpy(models, g_cached_models, count * sizeof(ai_model_info_t));

    return count;
}

static esp_err_t deepseek_set_model(const char *model_id)
{
    if (!model_id || strlen(model_id) == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    strncpy(g_current_model, model_id, AI_MAX_MODEL_ID_LEN - 1);
    g_current_model[AI_MAX_MODEL_ID_LEN - 1] = '\0';

    ESP_LOGI(TAG, "Model set to: %s", g_current_model);
    return ESP_OK;
}

static const char* deepseek_get_current_model(void)
{
    return g_current_model;
}

// Provider operations table
static const ai_provider_ops_t deepseek_ops = {
    .init = deepseek_init,
    .chat = deepseek_chat,
    .chat_with_history = deepseek_chat_with_history,
    .deinit = deepseek_deinit,
    .get_name = deepseek_get_name,
    .is_ready = deepseek_is_ready,
    .get_models = deepseek_get_models,
    .set_model = deepseek_set_model,
    .get_current_model = deepseek_get_current_model,
};

const ai_provider_ops_t* deepseek_get_ops(void)
{
    return &deepseek_ops;
}

ai_config_t deepseek_get_default_config(void)
{
    ai_config_t config = {
        .api_key = DEEPSEEK_API_KEY,
        .model = DEEPSEEK_MODEL_CHAT,
        .system_prompt = DEEPSEEK_DEFAULT_SYSTEM_PROMPT,
        .timeout_ms = 30000,
        .max_tokens = 500,  // 500 tokens 约 150-250 个汉字，足够完整回复
    };
    return config;
}
