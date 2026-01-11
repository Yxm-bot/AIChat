/**
 * @file xfyun_asr.c
 * @brief 讯飞实时语音识别API实现
 */

#include "xfyun_asr.h"
#include "esp_log.h"
#include "esp_websocket_client.h"
#include "esp_tls.h"
#include "esp_crt_bundle.h"
#include "mbedtls/md.h"
#include "mbedtls/base64.h"
#include "cJSON.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include <string.h>
#include <time.h>
#include <sys/time.h>

static const char *TAG = "XFYUN_ASR";

// 内部状态
typedef struct {
    xfyun_asr_config_t config;
    esp_websocket_client_handle_t ws_client;
    xfyun_asr_state_t state;
    xfyun_asr_result_cb_t result_cb;
    xfyun_asr_error_cb_t error_cb;
    xfyun_asr_state_cb_t state_cb;
    void *user_data;
    bool is_initialized;
    bool first_frame_sent;
    int frame_index;
    char result_buffer[1024];       // 累积识别结果
    SemaphoreHandle_t mutex;
} xfyun_asr_state_t_internal;

static xfyun_asr_state_t_internal s_asr = {0};

// 前向声明
static esp_err_t generate_auth_url(char *url_buf, size_t buf_size);
static void websocket_event_handler(void *handler_args, esp_event_base_t base,
                                     int32_t event_id, void *event_data);
static esp_err_t parse_response(const char *data, size_t len);
static void set_state(xfyun_asr_state_t new_state);

// Base64编码
static int base64_encode(const unsigned char *src, size_t src_len,
                         char *dst, size_t dst_size)
{
    size_t olen = 0;
    int ret = mbedtls_base64_encode((unsigned char *)dst, dst_size, &olen, src, src_len);
    if (ret == 0) {
        dst[olen] = '\0';
        return olen;
    }
    return -1;
}

// URL编码
static void url_encode(const char *src, char *dst, size_t dst_size)
{
    size_t i = 0, j = 0;
    while (src[i] && j < dst_size - 4) {
        char c = src[i++];
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') {
            dst[j++] = c;
        } else {
            snprintf(&dst[j], 4, "%%%02X", (unsigned char)c);
            j += 3;
        }
    }
    dst[j] = '\0';
}

// HMAC-SHA256签名
static int hmac_sha256(const char *key, size_t key_len,
                       const char *data, size_t data_len,
                       unsigned char *output)
{
    mbedtls_md_context_t ctx;
    mbedtls_md_init(&ctx);

    int ret = mbedtls_md_setup(&ctx, mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), 1);
    if (ret != 0) {
        mbedtls_md_free(&ctx);
        return ret;
    }

    ret = mbedtls_md_hmac_starts(&ctx, (const unsigned char *)key, key_len);
    if (ret != 0) {
        mbedtls_md_free(&ctx);
        return ret;
    }

    ret = mbedtls_md_hmac_update(&ctx, (const unsigned char *)data, data_len);
    if (ret != 0) {
        mbedtls_md_free(&ctx);
        return ret;
    }

    ret = mbedtls_md_hmac_finish(&ctx, output);
    mbedtls_md_free(&ctx);
    return ret;
}

// 生成RFC1123格式的日期字符串
static void get_rfc1123_date(char *buf, size_t size)
{
    time_t now;
    struct tm timeinfo;
    time(&now);
    gmtime_r(&now, &timeinfo);
    strftime(buf, size, "%a, %d %b %Y %H:%M:%S GMT", &timeinfo);
}

// 生成带签名的WebSocket URL
static esp_err_t generate_auth_url(char *url_buf, size_t buf_size)
{
    char date[64];
    get_rfc1123_date(date, sizeof(date));

    // 构建签名原文
    char signature_origin[256];
    snprintf(signature_origin, sizeof(signature_origin),
             "host: %s\ndate: %s\nGET %s HTTP/1.1",
             XFYUN_ASR_HOST, date, XFYUN_ASR_PATH);

    // HMAC-SHA256签名
    unsigned char hmac_result[32];
    if (hmac_sha256(s_asr.config.api_secret, strlen(s_asr.config.api_secret),
                    signature_origin, strlen(signature_origin), hmac_result) != 0) {
        ESP_LOGE(TAG, "HMAC-SHA256 failed");
        return ESP_FAIL;
    }

    // Base64编码签名
    char signature_sha[64];
    if (base64_encode(hmac_result, 32, signature_sha, sizeof(signature_sha)) < 0) {
        ESP_LOGE(TAG, "Base64 encode signature failed");
        return ESP_FAIL;
    }

    // 构建authorization原文
    char authorization_origin[512];
    snprintf(authorization_origin, sizeof(authorization_origin),
             "api_key=\"%s\", algorithm=\"hmac-sha256\", headers=\"host date request-line\", signature=\"%s\"",
             s_asr.config.api_key, signature_sha);

    // Base64编码authorization
    char authorization[512];
    if (base64_encode((unsigned char *)authorization_origin, strlen(authorization_origin),
                      authorization, sizeof(authorization)) < 0) {
        ESP_LOGE(TAG, "Base64 encode authorization failed");
        return ESP_FAIL;
    }

    // URL编码
    char date_encoded[128];
    char authorization_encoded[768];
    url_encode(date, date_encoded, sizeof(date_encoded));
    url_encode(authorization, authorization_encoded, sizeof(authorization_encoded));

    // 构建完整URL
    snprintf(url_buf, buf_size,
             "wss://%s%s?authorization=%s&date=%s&host=%s",
             XFYUN_ASR_HOST, XFYUN_ASR_PATH,
             authorization_encoded, date_encoded, XFYUN_ASR_HOST);

    return ESP_OK;
}

// 发送第一帧（包含参数）
static esp_err_t send_first_frame(const int16_t *pcm_data, size_t data_len)
{
    // Base64编码音频数据
    size_t base64_size = (data_len * 4 / 3) + 16;
    char *audio_base64 = malloc(base64_size);
    if (!audio_base64) {
        return ESP_ERR_NO_MEM;
    }

    if (base64_encode((unsigned char *)pcm_data, data_len, audio_base64, base64_size) < 0) {
        free(audio_base64);
        return ESP_FAIL;
    }

    // 构建JSON
    cJSON *root = cJSON_CreateObject();
    cJSON *common = cJSON_AddObjectToObject(root, "common");
    cJSON *business = cJSON_AddObjectToObject(root, "business");
    cJSON *data = cJSON_AddObjectToObject(root, "data");

    // common参数
    cJSON_AddStringToObject(common, "app_id", s_asr.config.app_id);

    // business参数
    cJSON_AddStringToObject(business, "language", s_asr.config.language);
    cJSON_AddStringToObject(business, "domain", s_asr.config.domain);
    cJSON_AddStringToObject(business, "accent", s_asr.config.accent);
    cJSON_AddNumberToObject(business, "vad_eos", s_asr.config.vad_eos);
    cJSON_AddStringToObject(business, "dwa", "wpgs");  // 开启动态修正

    // data参数
    cJSON_AddNumberToObject(data, "status", 0);  // 第一帧
    cJSON_AddStringToObject(data, "format", "audio/L16;rate=16000");
    cJSON_AddStringToObject(data, "encoding", "raw");
    cJSON_AddStringToObject(data, "audio", audio_base64);

    char *json_str = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    free(audio_base64);

    if (!json_str) {
        return ESP_ERR_NO_MEM;
    }

    int ret = esp_websocket_client_send_text(s_asr.ws_client, json_str, strlen(json_str), pdMS_TO_TICKS(5000));
    free(json_str);

    if (ret < 0) {
        ESP_LOGE(TAG, "Failed to send first frame");
        return ESP_FAIL;
    }

    s_asr.first_frame_sent = true;
    s_asr.frame_index = 1;
    return ESP_OK;
}

// 发送中间帧
static esp_err_t send_continue_frame(const int16_t *pcm_data, size_t data_len)
{
    // Base64编码音频数据
    size_t base64_size = (data_len * 4 / 3) + 16;
    char *audio_base64 = malloc(base64_size);
    if (!audio_base64) {
        return ESP_ERR_NO_MEM;
    }

    if (base64_encode((unsigned char *)pcm_data, data_len, audio_base64, base64_size) < 0) {
        free(audio_base64);
        return ESP_FAIL;
    }

    // 构建JSON
    cJSON *root = cJSON_CreateObject();
    cJSON *data = cJSON_AddObjectToObject(root, "data");

    cJSON_AddNumberToObject(data, "status", 1);  // 中间帧
    cJSON_AddStringToObject(data, "format", "audio/L16;rate=16000");
    cJSON_AddStringToObject(data, "encoding", "raw");
    cJSON_AddStringToObject(data, "audio", audio_base64);

    char *json_str = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    free(audio_base64);

    if (!json_str) {
        return ESP_ERR_NO_MEM;
    }

    int ret = esp_websocket_client_send_text(s_asr.ws_client, json_str, strlen(json_str), pdMS_TO_TICKS(5000));
    free(json_str);

    if (ret < 0) {
        ESP_LOGE(TAG, "Failed to send continue frame");
        return ESP_FAIL;
    }

    s_asr.frame_index++;
    return ESP_OK;
}

// 发送最后一帧
static esp_err_t send_last_frame(void)
{
    cJSON *root = cJSON_CreateObject();
    cJSON *data = cJSON_AddObjectToObject(root, "data");

    cJSON_AddNumberToObject(data, "status", 2);  // 最后一帧
    cJSON_AddStringToObject(data, "format", "audio/L16;rate=16000");
    cJSON_AddStringToObject(data, "encoding", "raw");
    cJSON_AddStringToObject(data, "audio", "");

    char *json_str = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);

    if (!json_str) {
        return ESP_ERR_NO_MEM;
    }

    int ret = esp_websocket_client_send_text(s_asr.ws_client, json_str, strlen(json_str), pdMS_TO_TICKS(5000));
    free(json_str);

    if (ret < 0) {
        ESP_LOGE(TAG, "Failed to send last frame");
        return ESP_FAIL;
    }

    return ESP_OK;
}

// 解析识别响应
static esp_err_t parse_response(const char *data, size_t len)
{
    cJSON *root = cJSON_ParseWithLength(data, len);
    if (!root) {
        ESP_LOGE(TAG, "Failed to parse response JSON");
        return ESP_FAIL;
    }

    // 检查错误码
    cJSON *code = cJSON_GetObjectItem(root, "code");
    if (code && code->valueint != 0) {
        cJSON *message = cJSON_GetObjectItem(root, "message");
        ESP_LOGE(TAG, "ASR error: code=%d, msg=%s",
                 code->valueint, message ? message->valuestring : "unknown");
        if (s_asr.error_cb) {
            s_asr.error_cb(code->valueint,
                          message ? message->valuestring : "unknown",
                          s_asr.user_data);
        }
        cJSON_Delete(root);
        return ESP_FAIL;
    }

    // 解析识别结果
    cJSON *data_obj = cJSON_GetObjectItem(root, "data");
    if (!data_obj) {
        cJSON_Delete(root);
        return ESP_OK;
    }

    cJSON *result = cJSON_GetObjectItem(data_obj, "result");
    if (!result) {
        cJSON_Delete(root);
        return ESP_OK;
    }

    // 获取状态（0:第一帧结果, 1:中间结果, 2:最后一帧结果）
    cJSON *status = cJSON_GetObjectItem(data_obj, "status");
    bool is_final = (status && status->valueint == 2);

    // 解析文本
    cJSON *ws_array = cJSON_GetObjectItem(result, "ws");
    if (ws_array && cJSON_IsArray(ws_array)) {
        char text_buffer[512] = {0};
        int pos = 0;

        cJSON *ws_item;
        cJSON_ArrayForEach(ws_item, ws_array) {
            cJSON *cw_array = cJSON_GetObjectItem(ws_item, "cw");
            if (cw_array && cJSON_IsArray(cw_array)) {
                cJSON *cw_item;
                cJSON_ArrayForEach(cw_item, cw_array) {
                    cJSON *w = cJSON_GetObjectItem(cw_item, "w");
                    if (w && w->valuestring) {
                        int word_len = strlen(w->valuestring);
                        if (pos + word_len < sizeof(text_buffer) - 1) {
                            strcpy(&text_buffer[pos], w->valuestring);
                            pos += word_len;
                        }
                    }
                }
            }
        }

        if (pos > 0) {
            // 检查是否是动态修正（pgs字段）
            cJSON *pgs = cJSON_GetObjectItem(result, "pgs");
            if (pgs && strcmp(pgs->valuestring, "rpl") == 0) {
                // 替换模式：替换之前的结果
                strncpy(s_asr.result_buffer, text_buffer, sizeof(s_asr.result_buffer) - 1);
            } else {
                // 追加模式
                if (strlen(s_asr.result_buffer) + pos < sizeof(s_asr.result_buffer) - 1) {
                    strcat(s_asr.result_buffer, text_buffer);
                }
            }
        }

        // 无论是否有文字，都要通知回调（特别是is_final时，voice_recognition需要知道会话结束）
        if (s_asr.result_cb && (pos > 0 || is_final)) {
            s_asr.result_cb(s_asr.result_buffer, is_final, s_asr.user_data);
        }
    }

    cJSON_Delete(root);
    return ESP_OK;
}

// 设置状态
static void set_state(xfyun_asr_state_t new_state)
{
    if (s_asr.state != new_state) {
        s_asr.state = new_state;
        if (s_asr.state_cb) {
            s_asr.state_cb(new_state, s_asr.user_data);
        }
    }
}

// WebSocket事件处理
static void websocket_event_handler(void *handler_args, esp_event_base_t base,
                                     int32_t event_id, void *event_data)
{
    esp_websocket_event_data_t *data = (esp_websocket_event_data_t *)event_data;

    switch (event_id) {
        case WEBSOCKET_EVENT_CONNECTED:
            ESP_LOGI(TAG, "WebSocket connected");
            set_state(XFYUN_ASR_STATE_CONNECTED);
            break;

        case WEBSOCKET_EVENT_DISCONNECTED:
            ESP_LOGI(TAG, "WebSocket disconnected");
            set_state(XFYUN_ASR_STATE_IDLE);
            break;

        case WEBSOCKET_EVENT_DATA:
            if (data->op_code == 0x01 && data->data_len > 0) {  // 文本数据
                parse_response(data->data_ptr, data->data_len);
            }
            break;

        case WEBSOCKET_EVENT_ERROR:
            ESP_LOGE(TAG, "WebSocket error");
            if (s_asr.error_cb) {
                s_asr.error_cb(-1, "WebSocket error", s_asr.user_data);
            }
            set_state(XFYUN_ASR_STATE_IDLE);
            break;

        default:
            break;
    }
}

xfyun_asr_config_t xfyun_asr_get_default_config(void)
{
    xfyun_asr_config_t config = {
        .app_id = NULL,
        .api_key = NULL,
        .api_secret = NULL,
        .language = "zh_cn",
        .domain = "iat",
        .accent = "mandarin",
        .vad_eos = 3000,
    };
    return config;
}

esp_err_t xfyun_asr_init(const xfyun_asr_config_t *config)
{
    if (s_asr.is_initialized) {
        ESP_LOGW(TAG, "Already initialized");
        return ESP_OK;
    }

    if (!config || !config->app_id || !config->api_key || !config->api_secret) {
        ESP_LOGE(TAG, "Invalid config: app_id, api_key, api_secret are required");
        return ESP_ERR_INVALID_ARG;
    }

    // 复制配置
    memset(&s_asr, 0, sizeof(s_asr));
    s_asr.config = *config;

    // 使用默认值
    if (!s_asr.config.language) s_asr.config.language = "zh_cn";
    if (!s_asr.config.domain) s_asr.config.domain = "iat";
    if (!s_asr.config.accent) s_asr.config.accent = "mandarin";
    if (s_asr.config.vad_eos == 0) s_asr.config.vad_eos = 3000;

    // 创建互斥锁
    s_asr.mutex = xSemaphoreCreateMutex();
    if (!s_asr.mutex) {
        ESP_LOGE(TAG, "Failed to create mutex");
        return ESP_ERR_NO_MEM;
    }

    s_asr.state = XFYUN_ASR_STATE_IDLE;
    s_asr.is_initialized = true;

    ESP_LOGI(TAG, "Xfyun ASR initialized (app_id: %s)", s_asr.config.app_id);
    return ESP_OK;
}

void xfyun_asr_set_callbacks(xfyun_asr_result_cb_t result_cb,
                              xfyun_asr_error_cb_t error_cb,
                              xfyun_asr_state_cb_t state_cb,
                              void *user_data)
{
    s_asr.result_cb = result_cb;
    s_asr.error_cb = error_cb;
    s_asr.state_cb = state_cb;
    s_asr.user_data = user_data;
}

esp_err_t xfyun_asr_start(void)
{
    if (!s_asr.is_initialized) {
        ESP_LOGE(TAG, "Not initialized");
        return ESP_ERR_INVALID_STATE;
    }

    if (s_asr.state != XFYUN_ASR_STATE_IDLE) {
        ESP_LOGW(TAG, "Already running");
        return ESP_OK;
    }

    // 生成带签名的URL
    char url[1024];
    if (generate_auth_url(url, sizeof(url)) != ESP_OK) {
        ESP_LOGE(TAG, "Failed to generate auth URL");
        return ESP_FAIL;
    }

    ESP_LOGD(TAG, "Connecting to: %s", url);

    // 配置WebSocket客户端（使用ESP-IDF内置证书包进行SSL验证）
    esp_websocket_client_config_t ws_cfg = {
        .uri = url,
        .buffer_size = 4096,
        .crt_bundle_attach = esp_crt_bundle_attach,  // 使用内置CA证书包
    };

    s_asr.ws_client = esp_websocket_client_init(&ws_cfg);
    if (!s_asr.ws_client) {
        ESP_LOGE(TAG, "Failed to init WebSocket client");
        return ESP_FAIL;
    }

    // 注册事件处理器
    esp_websocket_register_events(s_asr.ws_client, WEBSOCKET_EVENT_ANY,
                                   websocket_event_handler, NULL);

    // 重置状态
    s_asr.first_frame_sent = false;
    s_asr.frame_index = 0;
    s_asr.result_buffer[0] = '\0';

    set_state(XFYUN_ASR_STATE_CONNECTING);

    // 连接
    esp_err_t ret = esp_websocket_client_start(s_asr.ws_client);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to start WebSocket client: %s", esp_err_to_name(ret));
        esp_websocket_client_destroy(s_asr.ws_client);
        s_asr.ws_client = NULL;
        set_state(XFYUN_ASR_STATE_IDLE);
        return ret;
    }

    // 等待连接成功
    int timeout = 50;  // 5秒超时
    while (s_asr.state == XFYUN_ASR_STATE_CONNECTING && timeout > 0) {
        vTaskDelay(pdMS_TO_TICKS(100));
        timeout--;
    }

    if (s_asr.state != XFYUN_ASR_STATE_CONNECTED) {
        ESP_LOGE(TAG, "WebSocket connection timeout");
        xfyun_asr_stop();
        return ESP_ERR_TIMEOUT;
    }

    set_state(XFYUN_ASR_STATE_RECOGNIZING);
    ESP_LOGI(TAG, "ASR session started");
    return ESP_OK;
}

esp_err_t xfyun_asr_send_audio(const int16_t *pcm_data, size_t data_len)
{
    if (!s_asr.is_initialized || s_asr.state != XFYUN_ASR_STATE_RECOGNIZING) {
        return ESP_ERR_INVALID_STATE;
    }

    if (!pcm_data || data_len == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    xSemaphoreTake(s_asr.mutex, portMAX_DELAY);

    esp_err_t ret;
    if (!s_asr.first_frame_sent) {
        ret = send_first_frame(pcm_data, data_len);
    } else {
        ret = send_continue_frame(pcm_data, data_len);
    }

    xSemaphoreGive(s_asr.mutex);
    return ret;
}

esp_err_t xfyun_asr_finish(void)
{
    if (!s_asr.is_initialized || s_asr.state != XFYUN_ASR_STATE_RECOGNIZING) {
        return ESP_ERR_INVALID_STATE;
    }

    xSemaphoreTake(s_asr.mutex, portMAX_DELAY);
    esp_err_t ret = send_last_frame();
    xSemaphoreGive(s_asr.mutex);

    if (ret == ESP_OK) {
        ESP_LOGI(TAG, "Audio finished, waiting for final result...");
    }
    return ret;
}

void xfyun_asr_stop(void)
{
    if (s_asr.ws_client) {
        set_state(XFYUN_ASR_STATE_CLOSING);
        esp_websocket_client_stop(s_asr.ws_client);
        esp_websocket_client_destroy(s_asr.ws_client);
        s_asr.ws_client = NULL;
    }

    s_asr.first_frame_sent = false;
    s_asr.frame_index = 0;
    set_state(XFYUN_ASR_STATE_IDLE);

    ESP_LOGI(TAG, "ASR session stopped");
}

xfyun_asr_state_t xfyun_asr_get_state(void)
{
    return s_asr.state;
}

bool xfyun_asr_is_running(void)
{
    return s_asr.state == XFYUN_ASR_STATE_RECOGNIZING ||
           s_asr.state == XFYUN_ASR_STATE_CONNECTED;
}

void xfyun_asr_deinit(void)
{
    if (!s_asr.is_initialized) {
        return;
    }

    xfyun_asr_stop();

    if (s_asr.mutex) {
        vSemaphoreDelete(s_asr.mutex);
        s_asr.mutex = NULL;
    }

    s_asr.is_initialized = false;
    ESP_LOGI(TAG, "Xfyun ASR deinitialized");
}
