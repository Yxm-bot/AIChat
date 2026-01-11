/**
 * @file xfyun_tts.c
 * @brief 讯飞TTS语音合成模块实现
 */

#include "xfyun_tts.h"
#include "audio_player.h"
#include "esp_websocket_client.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "esp_crt_bundle.h"
#include "esp_tls.h"
#include "mbedtls/md.h"
#include "mbedtls/base64.h"
#include "cJSON.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "freertos/event_groups.h"
#include "freertos/queue.h"
#include <string.h>
#include <time.h>
#include <sys/time.h>

static const char *TAG = "XFYUN_TTS";

// 讯飞TTS API地址
#define XFYUN_TTS_HOST      "tts-api.xfyun.cn"
#define XFYUN_TTS_PATH      "/v2/tts"

// 事件标志
#define TTS_EVENT_DONE      BIT0
#define TTS_EVENT_ERROR     BIT1

// 接收缓冲区大小（使用PSRAM，512KB足够处理讯飞TTS最长回复）
#define TTS_RECV_BUFFER_SIZE    (512 * 1024)

// 音频队列配置
#define AUDIO_QUEUE_SIZE    24      // 队列深度（增大以支持长TTS）
#define SILENCE_SAMPLES     480     // 静音采样数(30ms@16kHz)

// 音频数据块结构（用于队列传输）
typedef struct {
    int16_t *data;      // PCM数据指针（堆内存，由播放任务释放）
    size_t samples;     // 采样数
    bool is_last;       // 是否是最后一块
} audio_chunk_t;

// 模块状态
typedef struct {
    xfyun_tts_config_t config;
    esp_websocket_client_handle_t ws_client;
    EventGroupHandle_t event_group;
    SemaphoreHandle_t mutex;

    xfyun_tts_done_cb_t done_cb;
    void *user_data;

    bool is_initialized;
    bool is_speaking;
    bool stop_requested;
    bool speak_success;

    // WebSocket分片接收缓冲区
    char *recv_buffer;
    size_t recv_len;

    // 音频播放队列和任务
    QueueHandle_t audio_queue;      // 音频数据队列
    TaskHandle_t play_task;         // 播放任务句柄
    bool play_task_running;         // 播放任务运行标志
    bool playback_started;          // 是否已开始播放（用于判断何时填充静音）
} xfyun_tts_state_t;

static xfyun_tts_state_t s_tts = {0};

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

// Base64解码
static int base64_decode(const char *src, size_t src_len,
                         unsigned char *dst, size_t dst_size, size_t *out_len)
{
    return mbedtls_base64_decode(dst, dst_size, out_len,
                                  (const unsigned char *)src, src_len);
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

// URL编码
static void url_encode(const char *src, char *dst, size_t dst_size)
{
    static const char *hex = "0123456789ABCDEF";
    size_t i = 0, j = 0;

    while (src[i] && j < dst_size - 3) {
        char c = src[i++];
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') {
            dst[j++] = c;
        } else {
            dst[j++] = '%';
            dst[j++] = hex[(c >> 4) & 0xF];
            dst[j++] = hex[c & 0xF];
        }
    }
    dst[j] = '\0';
}

// 生成认证URL
static esp_err_t generate_auth_url(char *url, size_t url_size)
{
    // 获取当前时间（RFC1123格式）
    time_t now;
    time(&now);
    struct tm timeinfo;
    gmtime_r(&now, &timeinfo);

    char date[64];
    strftime(date, sizeof(date), "%a, %d %b %Y %H:%M:%S GMT", &timeinfo);

    // 构建签名原文
    char signature_origin[256];
    snprintf(signature_origin, sizeof(signature_origin),
             "host: %s\ndate: %s\nGET %s HTTP/1.1",
             XFYUN_TTS_HOST, date, XFYUN_TTS_PATH);

    // HMAC-SHA256签名
    unsigned char hmac_result[32];
    if (hmac_sha256(s_tts.config.api_secret, strlen(s_tts.config.api_secret),
                    signature_origin, strlen(signature_origin),
                    hmac_result) != 0) {
        ESP_LOGE(TAG, "HMAC-SHA256 failed");
        return ESP_FAIL;
    }

    // Base64编码签名
    char signature_sha[64];
    if (base64_encode(hmac_result, 32, signature_sha, sizeof(signature_sha)) < 0) {
        ESP_LOGE(TAG, "Base64 encode failed");
        return ESP_FAIL;
    }

    // 构建authorization原文
    char auth_origin[512];
    snprintf(auth_origin, sizeof(auth_origin),
             "api_key=\"%s\", algorithm=\"hmac-sha256\", headers=\"host date request-line\", signature=\"%s\"",
             s_tts.config.api_key, signature_sha);

    // Base64编码authorization
    char authorization[768];
    if (base64_encode((unsigned char *)auth_origin, strlen(auth_origin),
                      authorization, sizeof(authorization)) < 0) {
        ESP_LOGE(TAG, "Base64 encode authorization failed");
        return ESP_FAIL;
    }

    // URL编码
    char date_encoded[128];
    char auth_encoded[1024];
    url_encode(date, date_encoded, sizeof(date_encoded));
    url_encode(authorization, auth_encoded, sizeof(auth_encoded));

    // 生成最终URL
    snprintf(url, url_size,
             "wss://%s%s?authorization=%s&date=%s&host=%s",
             XFYUN_TTS_HOST, XFYUN_TTS_PATH,
             auth_encoded, date_encoded, XFYUN_TTS_HOST);

    return ESP_OK;
}

// 轻量级JSON字段提取（不使用cJSON，避免大内存分配）
// 提取 "key":value 或 "key":"value" 格式的字段
static const char* find_json_field(const char *json, size_t json_len, const char *key,
                                    char *value_buf, size_t buf_size, int *int_value)
{
    // 构建搜索模式 "key":
    char pattern[64];
    snprintf(pattern, sizeof(pattern), "\"%s\":", key);

    const char *pos = strstr(json, pattern);
    if (!pos || (size_t)(pos - json) >= json_len) {
        return NULL;
    }

    pos += strlen(pattern);

    // 跳过空白
    while (*pos == ' ' || *pos == '\t') pos++;

    if (*pos == '"') {
        // 字符串值
        pos++;  // 跳过开引号
        const char *end = pos;
        while (*end && *end != '"') {
            if (*end == '\\' && *(end+1)) end++;  // 跳过转义
            end++;
        }

        if (value_buf && buf_size > 0) {
            size_t copy_len = end - pos;
            if (copy_len >= buf_size) copy_len = buf_size - 1;
            memcpy(value_buf, pos, copy_len);
            value_buf[copy_len] = '\0';
        }
        return pos;  // 返回字符串起始位置
    } else {
        // 数字值
        if (int_value) {
            *int_value = atoi(pos);
        }
        return pos;
    }
}

// 播放任务函数 - 从队列取数据播放，队列空时填充静音防止DMA循环
static void tts_play_task(void *arg)
{
    audio_chunk_t chunk;
    static int16_t silence[SILENCE_SAMPLES] = {0};

    ESP_LOGI(TAG, "TTS play task started");

    while (s_tts.play_task_running) {
        // 尝试从队列获取数据，超时50ms
        if (xQueueReceive(s_tts.audio_queue, &chunk, pdMS_TO_TICKS(50)) == pdTRUE) {
            // 成功获取数据，播放
            if (chunk.data && chunk.samples > 0) {
                s_tts.playback_started = true;  // 标记已开始播放

                if (chunk.is_last) {
                    // 最后一块：追加静音后一起写入，避免播放完后单独写入静音失败
                    // 静音300ms = 4800采样 (16kHz)
                    size_t silence_samples = SILENCE_SAMPLES * 10;
                    size_t total_samples = chunk.samples + silence_samples;
                    int16_t *buffer = malloc(total_samples * sizeof(int16_t));
                    if (buffer) {
                        memcpy(buffer, chunk.data, chunk.samples * sizeof(int16_t));
                        memset(buffer + chunk.samples, 0, silence_samples * sizeof(int16_t));
                        audio_player_write(buffer, total_samples, 3000);  // 增加超时，数据量大
                        free(buffer);
                    } else {
                        // 内存分配失败，至少写入原数据
                        ESP_LOGW(TAG, "Failed to alloc silence buffer, playing without tail");
                        audio_player_write(chunk.data, chunk.samples, 1000);
                    }
                } else {
                    audio_player_write(chunk.data, chunk.samples, 1000);
                }
                free(chunk.data);
            }

            // 如果是最后一块，通知完成
            if (chunk.is_last) {
                ESP_LOGI(TAG, "Last chunk played, signaling done");
                s_tts.speak_success = true;
                s_tts.playback_started = false;  // 重置标志
                xEventGroupSetBits(s_tts.event_group, TTS_EVENT_DONE);
            }
        } else if (s_tts.is_speaking && s_tts.playback_started) {
            // 只有在已经开始播放后，队列空时才写入静音防止DMA循环
            // 避免在WebSocket连接阶段就写入静音导致I2S超时
            audio_player_write(silence, SILENCE_SAMPLES, 100);
        }
        // 如果不在播放中或尚未开始播放，任务会在下次循环继续等待
    }

    ESP_LOGI(TAG, "TTS play task exiting");
    vTaskDelete(NULL);
}

// 静态包计数器
static int s_packet_count = 0;

// 解析TTS响应（轻量级，无需大内存分配）
static void parse_tts_response(const char *data, size_t len)
{
    // 1. 检查错误码 "code":xxx
    int code = -1;
    find_json_field(data, len, "code", NULL, 0, &code);

    if (code != 0) {
        char msg[64] = {0};
        find_json_field(data, len, "message", msg, sizeof(msg), NULL);
        ESP_LOGE(TAG, "TTS error: code=%d, msg=%s", code, msg);
        s_tts.speak_success = false;
        xEventGroupSetBits(s_tts.event_group, TTS_EVENT_ERROR);
        return;
    }

    s_packet_count++;
    int current_packet = s_packet_count;

    // 2. 先获取status字段，用于标记is_last
    int status = 0;
    find_json_field(data, len, "status", NULL, 0, &status);
    bool is_last = (status == 2);

    // 3. 查找 "audio":" 的位置
    const char *audio_marker = "\"audio\":\"";
    const char *audio_start = strstr(data, audio_marker);
    if (audio_start && (size_t)(audio_start - data) < len) {
        audio_start += strlen(audio_marker);

        // 查找audio字符串结束位置
        const char *audio_end = audio_start;
        while (*audio_end && *audio_end != '"' && (size_t)(audio_end - data) < len) {
            audio_end++;
        }

        size_t audio_b64_len = audio_end - audio_start;
        if (audio_b64_len > 0) {
            // Base64解码 - 直接在原位置解码到临时缓冲区
            // 解码后大小约为原始的3/4
            size_t decoded_size = (audio_b64_len * 3) / 4 + 4;
            unsigned char *decoded = malloc(decoded_size);

            if (decoded) {
                size_t out_len = 0;
                if (mbedtls_base64_decode(decoded, decoded_size, &out_len,
                                          (const unsigned char *)audio_start, audio_b64_len) == 0) {
                    // 播放音频（16位PCM）
                    size_t samples = out_len / sizeof(int16_t);
                    // 计算音频时长（毫秒）
                    int duration_ms = (int)(samples * 1000 / 16000);

                    ESP_LOGI(TAG, "[PKT %d] json=%d, b64=%d, pcm=%d, samples=%d, duration=%dms, is_last=%d",
                             current_packet, (int)len, (int)audio_b64_len,
                             (int)out_len, (int)samples, duration_ms, is_last);

                    if (samples > 0 && !s_tts.stop_requested) {
                        // 创建数据块放入队列（由播放任务负责释放内存）
                        audio_chunk_t chunk = {
                            .data = (int16_t *)decoded,
                            .samples = samples,
                            .is_last = is_last
                        };

                        // 放入队列（增大超时以等待播放任务消费）
                        if (xQueueSend(s_tts.audio_queue, &chunk, pdMS_TO_TICKS(3000)) == pdTRUE) {
                            ESP_LOGI(TAG, "[PKT %d] queued successfully", current_packet);
                            decoded = NULL;  // 防止后续free，由播放任务释放
                        } else {
                            ESP_LOGE(TAG, "[PKT %d] Failed to queue audio chunk", current_packet);
                            // 队列满，释放内存
                            free(decoded);
                            decoded = NULL;
                        }
                    } else {
                        free(decoded);
                        decoded = NULL;
                    }
                } else {
                    ESP_LOGW(TAG, "Base64 decode failed, len=%d", (int)audio_b64_len);
                    free(decoded);
                }
            } else {
                ESP_LOGE(TAG, "Failed to alloc decode buffer (%d bytes)", (int)decoded_size);
            }
        } else {
            ESP_LOGW(TAG, "[PKT %d] empty audio data", current_packet);
        }
    } else {
        ESP_LOGW(TAG, "[PKT %d] no audio field found", current_packet);
    }

    // 如果是最后一包但没有音频数据，也需要通知完成
    if (is_last && s_tts.audio_queue) {
        // 检查是否有音频数据入队，如果没有则直接通知完成
        if (uxQueueMessagesWaiting(s_tts.audio_queue) == 0) {
            ESP_LOGI(TAG, "TTS completed (no audio data)");
            s_packet_count = 0;
            s_tts.speak_success = true;
            xEventGroupSetBits(s_tts.event_group, TTS_EVENT_DONE);
        } else {
            ESP_LOGI(TAG, "TTS data received (total %d packets), waiting for playback", current_packet);
            s_packet_count = 0;
        }
    }
}

// 在缓冲区中查找完整的JSON对象，返回JSON结束位置（包含'}'），未找到返回-1
static int find_json_end(const char *buf, size_t len)
{
    int brace_count = 0;
    bool in_string = false;
    bool escape = false;

    for (size_t i = 0; i < len; i++) {
        char c = buf[i];

        if (escape) {
            escape = false;
            continue;
        }

        if (c == '\\' && in_string) {
            escape = true;
            continue;
        }

        if (c == '"') {
            in_string = !in_string;
            continue;
        }

        if (in_string) {
            continue;
        }

        if (c == '{') {
            brace_count++;
        } else if (c == '}') {
            brace_count--;
            if (brace_count == 0) {
                return (int)i;  // 找到完整JSON
            }
        }
    }

    return -1;  // 未找到完整JSON
}

// 处理缓冲区中的所有完整JSON消息
static void process_recv_buffer(void)
{
    while (s_tts.recv_len > 0) {
        // 跳过开头的空白字符
        size_t start = 0;
        while (start < s_tts.recv_len &&
               (s_tts.recv_buffer[start] == ' ' ||
                s_tts.recv_buffer[start] == '\n' ||
                s_tts.recv_buffer[start] == '\r' ||
                s_tts.recv_buffer[start] == '\t')) {
            start++;
        }

        if (start > 0) {
            // 移除开头的空白
            memmove(s_tts.recv_buffer, s_tts.recv_buffer + start, s_tts.recv_len - start);
            s_tts.recv_len -= start;
            s_tts.recv_buffer[s_tts.recv_len] = '\0';
        }

        if (s_tts.recv_len == 0 || s_tts.recv_buffer[0] != '{') {
            break;  // 没有数据或不是JSON开头
        }

        // 查找完整JSON
        int json_end = find_json_end(s_tts.recv_buffer, s_tts.recv_len);
        ESP_LOGI(TAG, "[DEBUG] recv_len=%d, json_end=%d", (int)s_tts.recv_len, json_end);
        if (json_end < 0) {
            break;  // JSON不完整，等待更多数据
        }

        // 解析这个完整的JSON
        size_t json_len = json_end + 1;
        ESP_LOGI(TAG, "[DEBUG] Parsing JSON len=%d, first 50: %.50s", (int)json_len, s_tts.recv_buffer);
        ESP_LOGI(TAG, "[DEBUG] JSON last 50: %.50s", s_tts.recv_buffer + json_len - 50);
        parse_tts_response(s_tts.recv_buffer, json_len);

        // 从缓冲区移除已处理的JSON
        if (json_len < s_tts.recv_len) {
            memmove(s_tts.recv_buffer, s_tts.recv_buffer + json_len, s_tts.recv_len - json_len);
            s_tts.recv_len -= json_len;
            s_tts.recv_buffer[s_tts.recv_len] = '\0';
        } else {
            s_tts.recv_len = 0;
            s_tts.recv_buffer[0] = '\0';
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
            break;

        case WEBSOCKET_EVENT_DISCONNECTED:
            ESP_LOGI(TAG, "WebSocket disconnected");
            if (s_tts.is_speaking) {
                xEventGroupSetBits(s_tts.event_group, TTS_EVENT_DONE);
            }
            break;

        case WEBSOCKET_EVENT_DATA:
            if (data->op_code == 0x01 && data->data_len > 0) {
                // 文本数据帧
                if (!s_tts.recv_buffer) {
                    ESP_LOGE(TAG, "Recv buffer not allocated");
                    break;
                }

                // 累积数据到缓冲区
                size_t copy_len = data->data_len;
                if (s_tts.recv_len + copy_len > TTS_RECV_BUFFER_SIZE - 1) {
                    ESP_LOGW(TAG, "Recv buffer overflow, truncating");
                    copy_len = TTS_RECV_BUFFER_SIZE - 1 - s_tts.recv_len;
                }

                if (copy_len > 0) {
                    memcpy(s_tts.recv_buffer + s_tts.recv_len, data->data_ptr, copy_len);
                    s_tts.recv_len += copy_len;
                    s_tts.recv_buffer[s_tts.recv_len] = '\0';
                }

                // 处理缓冲区中的所有完整JSON
                process_recv_buffer();
            }
            break;

        case WEBSOCKET_EVENT_ERROR:
            ESP_LOGE(TAG, "WebSocket error");
            s_tts.speak_success = false;
            xEventGroupSetBits(s_tts.event_group, TTS_EVENT_ERROR);
            break;

        default:
            break;
    }
}

// 发送TTS请求
static esp_err_t send_tts_request(const char *text)
{
    // Base64编码文本
    size_t text_len = strlen(text);
    size_t encoded_size = (text_len * 4 / 3) + 8;
    char *text_encoded = malloc(encoded_size);
    if (!text_encoded) {
        return ESP_ERR_NO_MEM;
    }

    if (base64_encode((unsigned char *)text, text_len,
                      text_encoded, encoded_size) < 0) {
        free(text_encoded);
        return ESP_FAIL;
    }

    // 构建JSON请求
    cJSON *root = cJSON_CreateObject();

    // common
    cJSON *common = cJSON_CreateObject();
    cJSON_AddStringToObject(common, "app_id", s_tts.config.app_id);
    cJSON_AddItemToObject(root, "common", common);

    // business
    cJSON *business = cJSON_CreateObject();
    cJSON_AddStringToObject(business, "aue", "raw");  // PCM格式
    cJSON_AddStringToObject(business, "auf", "audio/L16;rate=16000");  // 16kHz
    cJSON_AddStringToObject(business, "vcn", s_tts.config.voice_name);
    cJSON_AddNumberToObject(business, "speed", s_tts.config.speed);
    cJSON_AddNumberToObject(business, "volume", s_tts.config.volume);
    cJSON_AddNumberToObject(business, "pitch", s_tts.config.pitch);
    cJSON_AddStringToObject(business, "tte", "UTF8");
    cJSON_AddItemToObject(root, "business", business);

    // data
    cJSON *data = cJSON_CreateObject();
    cJSON_AddNumberToObject(data, "status", 2);  // 一次性发送
    cJSON_AddStringToObject(data, "text", text_encoded);
    cJSON_AddItemToObject(root, "data", data);

    char *json_str = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    free(text_encoded);

    if (!json_str) {
        return ESP_ERR_NO_MEM;
    }

    // 发送请求
    int ret = esp_websocket_client_send_text(s_tts.ws_client, json_str,
                                              strlen(json_str), pdMS_TO_TICKS(5000));
    free(json_str);

    if (ret < 0) {
        ESP_LOGE(TAG, "Failed to send TTS request");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "TTS request sent, text length=%d", text_len);
    return ESP_OK;
}

xfyun_tts_config_t xfyun_tts_get_default_config(void)
{
    xfyun_tts_config_t config = {
        .app_id = NULL,
        .api_key = NULL,
        .api_secret = NULL,
        .voice_name = "xiaoyan",
        .speed = 50,
        .volume = 50,
        .pitch = 50,
    };
    return config;
}

esp_err_t xfyun_tts_init(const xfyun_tts_config_t *config)
{
    if (s_tts.is_initialized) {
        ESP_LOGW(TAG, "Already initialized");
        return ESP_OK;
    }

    if (!config || !config->app_id || !config->api_key || !config->api_secret) {
        ESP_LOGE(TAG, "Invalid config");
        return ESP_ERR_INVALID_ARG;
    }

    // 保存配置
    s_tts.config = *config;
    if (!s_tts.config.voice_name) {
        s_tts.config.voice_name = "xiaoyan";
    }

    // 创建事件组和互斥锁
    s_tts.event_group = xEventGroupCreate();
    s_tts.mutex = xSemaphoreCreateMutex();

    if (!s_tts.event_group || !s_tts.mutex) {
        ESP_LOGE(TAG, "Failed to create sync primitives");
        return ESP_ERR_NO_MEM;
    }

    // 创建音频队列
    s_tts.audio_queue = xQueueCreate(AUDIO_QUEUE_SIZE, sizeof(audio_chunk_t));
    if (!s_tts.audio_queue) {
        ESP_LOGE(TAG, "Failed to create audio queue");
        return ESP_ERR_NO_MEM;
    }

    // 初始化audio_player（如果尚未初始化）
    esp_err_t ret = audio_player_init(NULL);
    if (ret != ESP_OK && ret != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "Failed to init audio player");
        return ret;
    }

    s_tts.is_initialized = true;
    ESP_LOGI(TAG, "TTS initialized (app_id: %s, voice: %s)",
             s_tts.config.app_id, s_tts.config.voice_name);

    return ESP_OK;
}

esp_err_t xfyun_tts_speak(const char *text)
{
    if (!s_tts.is_initialized) {
        ESP_LOGE(TAG, "Not initialized");
        return ESP_ERR_INVALID_STATE;
    }

    if (!text || strlen(text) == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    xSemaphoreTake(s_tts.mutex, portMAX_DELAY);

    if (s_tts.is_speaking) {
        ESP_LOGW(TAG, "Already speaking, stopping current");
        xfyun_tts_stop();
    }

    s_tts.is_speaking = true;
    s_tts.stop_requested = false;
    s_tts.speak_success = false;
    s_tts.playback_started = false;  // 重置播放开始标志
    s_tts.recv_len = 0;
    xEventGroupClearBits(s_tts.event_group, TTS_EVENT_DONE | TTS_EVENT_ERROR);

    // 清空队列中的旧数据
    audio_chunk_t dummy;
    while (xQueueReceive(s_tts.audio_queue, &dummy, 0) == pdTRUE) {
        if (dummy.data) free(dummy.data);
    }

    // 启动播放任务（如果尚未启动）
    if (!s_tts.play_task) {
        s_tts.play_task_running = true;
        xTaskCreate(tts_play_task, "tts_play", 4096, NULL, 5, &s_tts.play_task);
    }

    // 分配接收缓冲区
    s_tts.recv_buffer = malloc(TTS_RECV_BUFFER_SIZE);
    if (!s_tts.recv_buffer) {
        ESP_LOGE(TAG, "Failed to allocate recv buffer");
        s_tts.is_speaking = false;
        xSemaphoreGive(s_tts.mutex);
        return ESP_ERR_NO_MEM;
    }

    // 生成认证URL
    char url[2048];
    esp_err_t ret = generate_auth_url(url, sizeof(url));
    if (ret != ESP_OK) {
        free(s_tts.recv_buffer);
        s_tts.recv_buffer = NULL;
        s_tts.is_speaking = false;
        xSemaphoreGive(s_tts.mutex);
        return ret;
    }

    // 创建WebSocket客户端
    esp_websocket_client_config_t ws_cfg = {
        .uri = url,
        .buffer_size = 8192,
        .crt_bundle_attach = esp_crt_bundle_attach,
    };

    s_tts.ws_client = esp_websocket_client_init(&ws_cfg);
    if (!s_tts.ws_client) {
        ESP_LOGE(TAG, "Failed to create WebSocket client");
        free(s_tts.recv_buffer);
        s_tts.recv_buffer = NULL;
        s_tts.is_speaking = false;
        xSemaphoreGive(s_tts.mutex);
        return ESP_FAIL;
    }

    // 注册事件处理
    esp_websocket_register_events(s_tts.ws_client, WEBSOCKET_EVENT_ANY,
                                   websocket_event_handler, NULL);

    // 连接
    ret = esp_websocket_client_start(s_tts.ws_client);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to start WebSocket client");
        esp_websocket_client_destroy(s_tts.ws_client);
        s_tts.ws_client = NULL;
        free(s_tts.recv_buffer);
        s_tts.recv_buffer = NULL;
        s_tts.is_speaking = false;
        xSemaphoreGive(s_tts.mutex);
        return ret;
    }

    // 等待连接
    int timeout = 50;  // 5秒
    while (!esp_websocket_client_is_connected(s_tts.ws_client) && timeout > 0) {
        vTaskDelay(pdMS_TO_TICKS(100));
        timeout--;
    }

    if (!esp_websocket_client_is_connected(s_tts.ws_client)) {
        ESP_LOGE(TAG, "WebSocket connection timeout");
        esp_websocket_client_stop(s_tts.ws_client);
        esp_websocket_client_destroy(s_tts.ws_client);
        s_tts.ws_client = NULL;
        free(s_tts.recv_buffer);
        s_tts.recv_buffer = NULL;
        s_tts.is_speaking = false;
        xSemaphoreGive(s_tts.mutex);
        return ESP_ERR_TIMEOUT;
    }

    // 发送TTS请求
    ret = send_tts_request(text);
    if (ret != ESP_OK) {
        esp_websocket_client_stop(s_tts.ws_client);
        esp_websocket_client_destroy(s_tts.ws_client);
        s_tts.ws_client = NULL;
        free(s_tts.recv_buffer);
        s_tts.recv_buffer = NULL;
        s_tts.is_speaking = false;
        xSemaphoreGive(s_tts.mutex);
        return ret;
    }

    xSemaphoreGive(s_tts.mutex);

    // 等待完成
    EventBits_t bits = xEventGroupWaitBits(s_tts.event_group,
                                            TTS_EVENT_DONE | TTS_EVENT_ERROR,
                                            pdTRUE, pdFALSE,
                                            pdMS_TO_TICKS(60000));  // 60秒超时

    // 清理
    xSemaphoreTake(s_tts.mutex, portMAX_DELAY);

    if (s_tts.ws_client) {
        esp_websocket_client_stop(s_tts.ws_client);
        esp_websocket_client_destroy(s_tts.ws_client);
        s_tts.ws_client = NULL;
    }

    if (s_tts.recv_buffer) {
        free(s_tts.recv_buffer);
        s_tts.recv_buffer = NULL;
    }

    // 等待队列播放完毕（给播放任务足够时间处理所有数据）
    xSemaphoreGive(s_tts.mutex);  // 临时释放锁，让播放任务可以工作
    int wait_count = 0;
    while (uxQueueMessagesWaiting(s_tts.audio_queue) > 0 && wait_count < 100) {
        vTaskDelay(pdMS_TO_TICKS(50));
        wait_count++;
    }
    xSemaphoreTake(s_tts.mutex, portMAX_DELAY);  // 重新获取锁

    audio_player_stop();
    s_tts.is_speaking = false;

    bool success = s_tts.speak_success;
    xSemaphoreGive(s_tts.mutex);

    if (bits & TTS_EVENT_ERROR) {
        return ESP_FAIL;
    }

    if (!(bits & TTS_EVENT_DONE)) {
        ESP_LOGW(TAG, "TTS timeout");
        return ESP_ERR_TIMEOUT;
    }

    return success ? ESP_OK : ESP_FAIL;
}

esp_err_t xfyun_tts_speak_async(const char *text, xfyun_tts_done_cb_t done_cb, void *user_data)
{
    // 简单实现：创建任务异步执行
    // 实际项目中可以优化为不创建新任务
    s_tts.done_cb = done_cb;
    s_tts.user_data = user_data;

    // 同步调用，然后通知
    esp_err_t ret = xfyun_tts_speak(text);

    if (done_cb) {
        done_cb(ret == ESP_OK, user_data);
    }

    return ret;
}

void xfyun_tts_stop(void)
{
    if (!s_tts.is_speaking) {
        return;
    }

    ESP_LOGI(TAG, "Stopping TTS");
    s_tts.stop_requested = true;

    // 清空队列中的待播放数据
    audio_chunk_t dummy;
    while (xQueueReceive(s_tts.audio_queue, &dummy, 0) == pdTRUE) {
        if (dummy.data) free(dummy.data);
    }

    // 设置完成事件以解除等待
    xEventGroupSetBits(s_tts.event_group, TTS_EVENT_DONE);

    // 停止音频播放
    audio_player_stop();
}

bool xfyun_tts_is_speaking(void)
{
    return s_tts.is_speaking;
}

esp_err_t xfyun_tts_wait_done(uint32_t timeout_ms)
{
    if (!s_tts.is_speaking) {
        return ESP_OK;
    }

    TickType_t ticks = (timeout_ms == 0) ? portMAX_DELAY : pdMS_TO_TICKS(timeout_ms);

    EventBits_t bits = xEventGroupWaitBits(s_tts.event_group,
                                            TTS_EVENT_DONE | TTS_EVENT_ERROR,
                                            pdFALSE, pdFALSE, ticks);

    if (bits & (TTS_EVENT_DONE | TTS_EVENT_ERROR)) {
        return ESP_OK;
    }

    return ESP_ERR_TIMEOUT;
}

void xfyun_tts_deinit(void)
{
    if (!s_tts.is_initialized) {
        return;
    }

    xfyun_tts_stop();

    // 停止播放任务
    if (s_tts.play_task) {
        s_tts.play_task_running = false;
        // 发送一个空数据块唤醒任务
        audio_chunk_t dummy = {0};
        xQueueSend(s_tts.audio_queue, &dummy, pdMS_TO_TICKS(100));
        vTaskDelay(pdMS_TO_TICKS(200));  // 等待任务退出
        s_tts.play_task = NULL;
    }

    // 删除队列
    if (s_tts.audio_queue) {
        // 先清空队列
        audio_chunk_t chunk;
        while (xQueueReceive(s_tts.audio_queue, &chunk, 0) == pdTRUE) {
            if (chunk.data) free(chunk.data);
        }
        vQueueDelete(s_tts.audio_queue);
        s_tts.audio_queue = NULL;
    }

    if (s_tts.ws_client) {
        esp_websocket_client_stop(s_tts.ws_client);
        esp_websocket_client_destroy(s_tts.ws_client);
        s_tts.ws_client = NULL;
    }

    if (s_tts.recv_buffer) {
        free(s_tts.recv_buffer);
        s_tts.recv_buffer = NULL;
    }

    if (s_tts.event_group) {
        vEventGroupDelete(s_tts.event_group);
        s_tts.event_group = NULL;
    }

    if (s_tts.mutex) {
        vSemaphoreDelete(s_tts.mutex);
        s_tts.mutex = NULL;
    }

    s_tts.is_initialized = false;
    ESP_LOGI(TAG, "TTS deinitialized");
}
