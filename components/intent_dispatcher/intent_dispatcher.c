/**
 * @file intent_dispatcher.c
 * @brief 意图分发模块主逻辑
 *
 * 负责：
 * 1. 调用规则表进行意图解析
 * 2. 根据意图类型分发到对应处理器
 * 3. 管理处理器注册
 */

#include "intent_dispatcher.h"
#include "intent_handlers.h"
#include "esp_log.h"
#include <string.h>

static const char *TAG = "INTENT_DISP";

// 外部函数声明（来自 intent_rules.c）
extern intent_result_t intent_rules_match(const char *text);

// 处理器表
static intent_handler_t s_handlers[INTENT_TYPE_MAX] = {0};

// 设备控制回调
static device_control_cb_t s_device_cb = NULL;

// 模块初始化标志
static bool s_initialized = false;

// 聊天模式状态
static bool s_chat_mode = false;

/**
 * @brief 意图类型名称表（调试用）
 */
static const char* s_type_names[] = {
    [INTENT_UNKNOWN]        = "UNKNOWN",
    [INTENT_TIME_QUERY]     = "TIME_QUERY",
    [INTENT_WEATHER_QUERY]  = "WEATHER_QUERY",
    [INTENT_SYSTEM_INFO]    = "SYSTEM_INFO",
    [INTENT_VOLUME_CTRL]    = "VOLUME_CTRL",
    [INTENT_WIFI_CTRL]      = "WIFI_CTRL",
    [INTENT_CHAT_MODE]      = "CHAT_MODE",
    [INTENT_DEVICE_CTRL]    = "DEVICE_CTRL",
};

/**
 * @brief 聊天模式处理器
 */
static esp_err_t chat_mode_handler(const intent_result_t *result, intent_response_t *response)
{
    if (!result || !response) {
        return ESP_ERR_INVALID_ARG;
    }

    response->handled = true;
    response->success = true;

    if (strcmp(result->action, "enter") == 0) {
        if (s_chat_mode) {
            snprintf(response->tts_text, sizeof(response->tts_text), "已经在聊天模式了");
        } else {
            s_chat_mode = true;
            snprintf(response->tts_text, sizeof(response->tts_text),
                     "好的，进入聊天模式，你可以随便和我聊天了");
        }
        snprintf(response->display_text, sizeof(response->display_text), "聊天模式");
        ESP_LOGI(TAG, "Enter chat mode");

    } else if (strcmp(result->action, "exit") == 0) {
        if (!s_chat_mode) {
            snprintf(response->tts_text, sizeof(response->tts_text), "当前不在聊天模式");
        } else {
            s_chat_mode = false;
            snprintf(response->tts_text, sizeof(response->tts_text),
                     "好的，退出聊天模式");
        }
        snprintf(response->display_text, sizeof(response->display_text), "普通模式");
        ESP_LOGI(TAG, "Exit chat mode");
    }

    return ESP_OK;
}

/**
 * @brief 初始化意图分发模块
 */
esp_err_t intent_dispatcher_init(void)
{
    if (s_initialized) {
        ESP_LOGW(TAG, "Already initialized");
        return ESP_OK;
    }

    // 清空处理器表
    memset(s_handlers, 0, sizeof(s_handlers));

    // 注册内置处理器
    s_handlers[INTENT_TIME_QUERY]    = time_intent_handler;
    s_handlers[INTENT_WEATHER_QUERY] = weather_intent_handler;
    s_handlers[INTENT_VOLUME_CTRL]   = volume_intent_handler;
    s_handlers[INTENT_SYSTEM_INFO]   = system_intent_handler;
    s_handlers[INTENT_CHAT_MODE]     = chat_mode_handler;

    s_chat_mode = false;  // 默认普通模式
    s_initialized = true;
    ESP_LOGI(TAG, "Intent dispatcher initialized with %d handlers", 5);

    return ESP_OK;
}

/**
 * @brief 解析文本获取意图
 */
intent_result_t intent_parse(const char *text)
{
    intent_result_t result = {0};

    if (!text || strlen(text) == 0) {
        result.type = INTENT_UNKNOWN;
        return result;
    }

    // 调用规则匹配
    result = intent_rules_match(text);

    ESP_LOGI(TAG, "Parse: \"%s\" -> type=%s, action=%s, confidence=%d",
             text, intent_type_to_str(result.type), result.action, result.confidence);

    return result;
}

/**
 * @brief 执行意图
 */
intent_response_t intent_execute(const char *text)
{
    intent_response_t response = {0};
    response.handled = false;
    response.success = false;

    if (!s_initialized) {
        ESP_LOGE(TAG, "Not initialized, call intent_dispatcher_init() first");
        snprintf(response.tts_text, sizeof(response.tts_text), "系统未初始化");
        return response;
    }

    if (!text || strlen(text) == 0) {
        return response;
    }

    // 解析意图
    intent_result_t result = intent_parse(text);

    // 未识别的意图，返回未处理
    if (result.type == INTENT_UNKNOWN) {
        ESP_LOGI(TAG, "Unknown intent, fallback to AI chat");
        return response;
    }

    // 查找处理器
    intent_handler_t handler = s_handlers[result.type];

    if (handler == NULL) {
        ESP_LOGW(TAG, "No handler for type %s", intent_type_to_str(result.type));
        return response;
    }

    // 执行处理器
    ESP_LOGI(TAG, "Executing handler for %s", intent_type_to_str(result.type));
    esp_err_t err = handler(&result, &response);

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Handler failed: %s", esp_err_to_name(err));
        response.success = false;
    }

    return response;
}

/**
 * @brief 注册自定义意图处理器
 */
esp_err_t intent_register_handler(intent_type_t type, intent_handler_t handler)
{
    if (type <= INTENT_UNKNOWN || type >= INTENT_TYPE_MAX) {
        ESP_LOGE(TAG, "Invalid intent type: %d", type);
        return ESP_ERR_INVALID_ARG;
    }

    if (handler == NULL) {
        ESP_LOGE(TAG, "Handler cannot be NULL");
        return ESP_ERR_INVALID_ARG;
    }

    s_handlers[type] = handler;
    ESP_LOGI(TAG, "Registered handler for %s", intent_type_to_str(type));

    return ESP_OK;
}

/**
 * @brief 设置设备控制回调
 */
void intent_set_device_callback(device_control_cb_t callback)
{
    s_device_cb = callback;
    ESP_LOGI(TAG, "Device control callback %s",
             callback ? "registered" : "cleared");
}

/**
 * @brief 获取意图类型名称
 */
const char* intent_type_to_str(intent_type_t type)
{
    if (type >= 0 && type < INTENT_TYPE_MAX) {
        return s_type_names[type];
    }
    return "INVALID";
}

/**
 * @brief 检查是否处于聊天模式
 */
bool intent_is_chat_mode(void)
{
    return s_chat_mode;
}

/**
 * @brief 设置聊天模式
 */
void intent_set_chat_mode(bool enabled)
{
    s_chat_mode = enabled;
    ESP_LOGI(TAG, "Chat mode %s", enabled ? "enabled" : "disabled");
}
