/**
 * @file intent_dispatcher.h
 * @brief 意图分发模块 - 将语音识别结果分发到对应的处理器
 *
 * 设计原则：
 * 1. 低耦合：通过回调函数与外部模块交互
 * 2. 可扩展：支持注册自定义意图处理器
 * 3. 复用性：处理器独立，可单独使用
 */

#ifndef INTENT_DISPATCHER_H
#define INTENT_DISPATCHER_H

#include "esp_err.h"
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 意图类型枚举
 */
typedef enum {
    INTENT_UNKNOWN = 0,         // 未识别

    // 信息查询类
    INTENT_TIME_QUERY,          // 时间查询
    INTENT_WEATHER_QUERY,       // 天气查询
    INTENT_SYSTEM_INFO,         // 系统信息查询

    // 系统控制类
    INTENT_VOLUME_CTRL,         // 音量控制
    INTENT_WIFI_CTRL,           // WiFi控制

    // 模式切换
    INTENT_CHAT_MODE,           // 聊天模式控制（进入/退出）

    // 设备控制类（预留）
    INTENT_DEVICE_CTRL,         // 智能设备控制

    INTENT_TYPE_MAX
} intent_type_t;

/**
 * @brief 意图解析结果
 */
typedef struct {
    intent_type_t type;         // 意图类型
    char action[32];            // 动作（如 "time", "volume_up"）
    char target[32];            // 目标（如 "灯", "空调"）
    int  param_int;             // 整数参数（如音量值50）
    char param_str[64];         // 字符串参数
    int  confidence;            // 置信度 0-100
} intent_result_t;

/**
 * @brief 意图执行响应
 */
typedef struct {
    bool handled;               // 是否已处理（false则走AI兜底）
    bool success;               // 处理是否成功
    char tts_text[256];         // TTS播报文本
    char display_text[64];      // OLED显示文本
} intent_response_t;

/**
 * @brief 意图处理器回调函数类型
 * @param result 解析后的意图结果
 * @param response 输出响应（由处理器填充）
 * @return ESP_OK 处理成功，其他表示失败
 */
typedef esp_err_t (*intent_handler_t)(const intent_result_t *result, intent_response_t *response);

/**
 * @brief 设备控制回调函数类型（预留扩展）
 * @param device 设备名称
 * @param action 动作
 * @param param 参数
 * @return ESP_OK 成功
 */
typedef esp_err_t (*device_control_cb_t)(const char *device, const char *action, const char *param);

/**
 * @brief 初始化意图分发模块
 * @return ESP_OK 成功
 */
esp_err_t intent_dispatcher_init(void);

/**
 * @brief 解析文本获取意图（仅解析，不执行）
 * @param text 输入文本
 * @return 解析结果
 */
intent_result_t intent_parse(const char *text);

/**
 * @brief 执行意图（解析+处理）
 * @param text 输入文本
 * @return 执行响应
 */
intent_response_t intent_execute(const char *text);

/**
 * @brief 注册自定义意图处理器
 * @param type 意图类型
 * @param handler 处理器函数
 * @return ESP_OK 成功
 */
esp_err_t intent_register_handler(intent_type_t type, intent_handler_t handler);

/**
 * @brief 设置设备控制回调（用于扩展智能家居）
 * @param callback 回调函数
 */
void intent_set_device_callback(device_control_cb_t callback);

/**
 * @brief 获取意图类型名称（调试用）
 * @param type 意图类型
 * @return 类型名称字符串
 */
const char* intent_type_to_str(intent_type_t type);

/**
 * @brief 检查是否处于聊天模式
 * @return true 聊天模式，false 普通模式
 */
bool intent_is_chat_mode(void);

/**
 * @brief 设置聊天模式
 * @param enabled true 进入聊天模式，false 退出聊天模式
 */
void intent_set_chat_mode(bool enabled);

#ifdef __cplusplus
}
#endif

#endif // INTENT_DISPATCHER_H
