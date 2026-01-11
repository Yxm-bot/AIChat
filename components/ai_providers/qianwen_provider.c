/**
 * @file qianwen_provider.c
 * @brief Alibaba Qianwen (Tongyi Qianwen) AI provider implementation
 */

#include "qianwen_provider.h"
#include <string.h>
#include <stdlib.h>
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_tls.h"
#include "esp_crt_bundle.h"
#include "cJSON.h"

static const char *TAG = "QIANWEN";

// Response buffer for HTTP data
#define RESPONSE_BUFFER_SIZE 4096
static char response_buffer[RESPONSE_BUFFER_SIZE];
static int response_len = 0;

// Provider state
static bool g_initialized = false;
static ai_config_t g_config;
static const char *g_api_key = QIANWEN_API_KEY;  // Use hardcoded key
static char g_current_model[AI_MAX_MODEL_ID_LEN] = "qwen-plus";  // Default model

// Hardcoded model list for Qianwen
typedef struct {
    const char *id;
    const char *name;
} qianwen_model_def_t;

static const qianwen_model_def_t QIANWEN_MODELS[] = {
    {"qwen-max",   "通义千问-Max"},
    {"qwen-plus",  "通义千问-Plus"},
    {"qwen-turbo", "通义千问-Turbo"},
    {"qwen-long",  "通义千问-Long"},
};
#define QIANWEN_MODEL_COUNT (sizeof(QIANWEN_MODELS) / sizeof(QIANWEN_MODELS[0]))

/**
 * @brief HTTP event handler
 */
static esp_err_t http_event_handler(esp_http_client_event_t *evt)
{
    switch (evt->event_id) {
        case HTTP_EVENT_ON_DATA:
            if (!esp_http_client_is_chunked_response(evt->client)) {
                if (response_len + evt->data_len < RESPONSE_BUFFER_SIZE - 1) {
                    memcpy(response_buffer + response_len, evt->data, evt->data_len);
                    response_len += evt->data_len;
                    response_buffer[response_len] = '\0';
                } else {
                    ESP_LOGW(TAG, "Response buffer overflow, truncating");
                }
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
 * @brief Build JSON request body for Qianwen API
 */
static char* build_request_body(const ai_message_t *history, int history_count,
                                 const char *user_input)
{
    cJSON *root = cJSON_CreateObject();
    if (!root) return NULL;

    // Add model (use current model)
    cJSON_AddStringToObject(root, "model", g_current_model);

    // Create input object
    cJSON *input = cJSON_CreateObject();
    cJSON *messages = cJSON_CreateArray();

    // Add system message
    cJSON *system_msg = cJSON_CreateObject();
    cJSON_AddStringToObject(system_msg, "role", "system");
    cJSON_AddStringToObject(system_msg, "content",
        g_config.system_prompt ? g_config.system_prompt : QIANWEN_DEFAULT_SYSTEM_PROMPT);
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

    cJSON_AddItemToObject(input, "messages", messages);
    cJSON_AddItemToObject(root, "input", input);

    // Add parameters
    cJSON *params = cJSON_CreateObject();
    cJSON_AddStringToObject(params, "result_format", "message");
    if (g_config.max_tokens > 0) {
        cJSON_AddNumberToObject(params, "max_tokens", g_config.max_tokens);
    }
    cJSON_AddItemToObject(root, "parameters", params);

    char *body = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);

    return body;
}

/**
 * @brief Parse response from Qianwen API
 */
static esp_err_t parse_response(const char *response_json, char *output, size_t output_size)
{
    cJSON *root = cJSON_Parse(response_json);
    if (!root) {
        ESP_LOGE(TAG, "Failed to parse JSON response");
        return ESP_ERR_INVALID_RESPONSE;
    }

    // Check for error
    cJSON *code = cJSON_GetObjectItem(root, "code");
    if (code && cJSON_IsString(code)) {
        cJSON *message = cJSON_GetObjectItem(root, "message");
        ESP_LOGE(TAG, "API Error: %s - %s",
                 code->valuestring,
                 message ? message->valuestring : "Unknown");
        cJSON_Delete(root);
        snprintf(output, output_size, "API Error: %s", code->valuestring);
        return ESP_ERR_INVALID_RESPONSE;
    }

    // Parse successful response
    // Response format: {"output":{"choices":[{"message":{"role":"assistant","content":"..."}}]}}
    cJSON *output_obj = cJSON_GetObjectItem(root, "output");
    if (!output_obj) {
        ESP_LOGE(TAG, "No 'output' field in response");
        cJSON_Delete(root);
        return ESP_ERR_INVALID_RESPONSE;
    }

    cJSON *choices = cJSON_GetObjectItem(output_obj, "choices");
    if (!choices || !cJSON_IsArray(choices) || cJSON_GetArraySize(choices) == 0) {
        // Try alternative format: {"output":{"text":"..."}}
        cJSON *text = cJSON_GetObjectItem(output_obj, "text");
        if (text && cJSON_IsString(text)) {
            strncpy(output, text->valuestring, output_size - 1);
            output[output_size - 1] = '\0';
            cJSON_Delete(root);
            return ESP_OK;
        }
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

    cJSON *content = cJSON_GetObjectItem(message, "content");
    if (!content || !cJSON_IsString(content)) {
        ESP_LOGE(TAG, "No 'content' in message");
        cJSON_Delete(root);
        return ESP_ERR_INVALID_RESPONSE;
    }

    strncpy(output, content->valuestring, output_size - 1);
    output[output_size - 1] = '\0';

    // Log usage info
    cJSON *usage = cJSON_GetObjectItem(root, "usage");
    if (usage) {
        cJSON *input_tokens = cJSON_GetObjectItem(usage, "input_tokens");
        cJSON *output_tokens = cJSON_GetObjectItem(usage, "output_tokens");
        ESP_LOGI(TAG, "Usage: input=%d, output=%d tokens",
                 input_tokens ? input_tokens->valueint : 0,
                 output_tokens ? output_tokens->valueint : 0);
    }

    cJSON_Delete(root);
    return ESP_OK;
}

/**
 * @brief Send HTTP POST request to Qianwen API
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
        .url = QIANWEN_API_URL,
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

    ESP_LOGI(TAG, "Sending request to Qianwen API...");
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
static esp_err_t qianwen_chat_with_history(const ai_message_t *history, int history_count,
                                            const char *input, char *output, size_t output_size);

static esp_err_t qianwen_init(const ai_config_t *config)
{
    if (!config) {
        return ESP_ERR_INVALID_ARG;
    }

    // Copy configuration
    memcpy(&g_config, config, sizeof(ai_config_t));

    // Use hardcoded API key (ignore config->api_key)
    g_api_key = QIANWEN_API_KEY;

    ESP_LOGI(TAG, "Using hardcoded API key (length=%d)", strlen(g_api_key));

    g_initialized = true;
    ESP_LOGI(TAG, "Qianwen provider initialized, model=%s",
             g_config.model ? g_config.model : QIANWEN_MODEL_TURBO);

    return ESP_OK;
}

static esp_err_t qianwen_chat(const char *input, char *output, size_t output_size)
{
    return qianwen_chat_with_history(NULL, 0, input, output, output_size);
}

static esp_err_t qianwen_chat_with_history(const ai_message_t *history, int history_count,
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

static void qianwen_deinit(void)
{
    g_initialized = false;
    ESP_LOGI(TAG, "Qianwen provider deinitialized");
}

static const char* qianwen_get_name(void)
{
    return "Qianwen";
}

static bool qianwen_is_ready(void)
{
    return g_initialized && g_api_key && strlen(g_api_key) > 0;
}

static int qianwen_get_models(ai_model_info_t *models, int max_count)
{
    if (!models || max_count <= 0) {
        return -1;
    }

    int count = (max_count < QIANWEN_MODEL_COUNT) ? max_count : QIANWEN_MODEL_COUNT;

    for (int i = 0; i < count; i++) {
        strncpy(models[i].id, QIANWEN_MODELS[i].id, AI_MAX_MODEL_ID_LEN - 1);
        models[i].id[AI_MAX_MODEL_ID_LEN - 1] = '\0';
        strncpy(models[i].name, QIANWEN_MODELS[i].name, AI_MAX_MODEL_NAME_LEN - 1);
        models[i].name[AI_MAX_MODEL_NAME_LEN - 1] = '\0';
    }

    return count;
}

static esp_err_t qianwen_set_model(const char *model_id)
{
    if (!model_id || strlen(model_id) == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    // Validate model ID
    bool valid = false;
    for (int i = 0; i < QIANWEN_MODEL_COUNT; i++) {
        if (strcmp(model_id, QIANWEN_MODELS[i].id) == 0) {
            valid = true;
            break;
        }
    }

    if (!valid) {
        ESP_LOGE(TAG, "Invalid model ID: %s", model_id);
        return ESP_ERR_INVALID_ARG;
    }

    strncpy(g_current_model, model_id, AI_MAX_MODEL_ID_LEN - 1);
    g_current_model[AI_MAX_MODEL_ID_LEN - 1] = '\0';

    ESP_LOGI(TAG, "Model set to: %s", g_current_model);
    return ESP_OK;
}

static const char* qianwen_get_current_model(void)
{
    return g_current_model;
}

// Provider operations table
static const ai_provider_ops_t qianwen_ops = {
    .init = qianwen_init,
    .chat = qianwen_chat,
    .chat_with_history = qianwen_chat_with_history,
    .deinit = qianwen_deinit,
    .get_name = qianwen_get_name,
    .is_ready = qianwen_is_ready,
    .get_models = qianwen_get_models,
    .set_model = qianwen_set_model,
    .get_current_model = qianwen_get_current_model,
};

const ai_provider_ops_t* qianwen_get_ops(void)
{
    return &qianwen_ops;
}

ai_config_t qianwen_get_default_config(void)
{
    ai_config_t config = {
        .api_key = QIANWEN_API_KEY,
        .model = QIANWEN_MODEL_TURBO,
        .system_prompt = QIANWEN_DEFAULT_SYSTEM_PROMPT,
        .timeout_ms = 30000,
        .max_tokens = 150,
    };
    return config;
}
