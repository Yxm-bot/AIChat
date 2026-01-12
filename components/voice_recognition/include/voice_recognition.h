/**
 * @file voice_recognition.h
 * @brief 语音识别主模块
 *
 * 整合麦克风录音、讯飞ASR、唤醒词检测、静音检测等功能
 * 实现完整的语音交互流程
 */

#ifndef VOICE_RECOGNITION_H
#define VOICE_RECOGNITION_H

#include "esp_err.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// 语音识别状态
typedef enum {
    VOICE_STATE_IDLE,           // 空闲：等待唤醒词
    VOICE_STATE_WAKEUP,         // 唤醒：检测到唤醒词，准备接收命令
    VOICE_STATE_LISTENING,      // 监听：录音中
    VOICE_STATE_RECOGNIZING,    // 识别：等待识别结果
    VOICE_STATE_PROCESSING,     // 处理：发送到AI
    VOICE_STATE_RESPONDING,     // 回复：显示AI回复
} voice_state_t;

// 配置结构体
typedef struct {
    // 讯飞API凭证（必填）
    const char *xfyun_app_id;
    const char *xfyun_api_key;
    const char *xfyun_api_secret;

    // 唤醒词（默认"小爱同学"）
    const char *wake_word;

    // 退出词（默认"关闭对话"）
    const char *exit_word;

    // VAD参数
    int vad_threshold;              // 静音阈值（默认500）
    int vad_silence_duration_ms;    // 静音持续时间触发识别（默认1500ms）
    int wake_timeout_ms;            // 唤醒后等待命令超时（默认10000ms）

    // 麦克风GPIO（默认GPIO 4/5/6）
    int mic_bclk_pin;
    int mic_ws_pin;
    int mic_data_pin;
} voice_recognition_config_t;

// 识别结果回调（用于自定义处理识别结果）
typedef void (*voice_result_callback_t)(const char *text, bool is_wake_word, void *user_data);

// 状态变化回调
typedef void (*voice_state_callback_t)(voice_state_t state, void *user_data);

// 命令处理回调（识别到有效命令文本时触发，由外部处理AI对话等逻辑）
typedef void (*voice_command_callback_t)(const char *command_text, void *user_data);

/**
 * @brief 获取默认配置
 * @return 默认配置（需要填入讯飞API凭证）
 */
voice_recognition_config_t voice_recognition_get_default_config(void);

/**
 * @brief 初始化语音识别模块
 * @param config 配置参数
 * @return ESP_OK成功
 */
esp_err_t voice_recognition_init(const voice_recognition_config_t *config);

/**
 * @brief 启动语音识别（开始监听唤醒词）
 * @return ESP_OK成功
 */
esp_err_t voice_recognition_start(void);

/**
 * @brief 停止语音识别
 */
void voice_recognition_stop(void);

/**
 * @brief 手动触发唤醒（跳过唤醒词检测）
 *
 * 用于按键触发或其他方式触发
 */
void voice_recognition_trigger_wakeup(void);

/**
 * @brief 手动退出唤醒状态（返回空闲）
 */
void voice_recognition_exit_wakeup(void);

/**
 * @brief 获取当前状态
 * @return 当前状态
 */
voice_state_t voice_recognition_get_state(void);

/**
 * @brief 设置识别结果回调
 * @param callback 回调函数
 * @param user_data 用户数据
 */
void voice_recognition_set_result_callback(voice_result_callback_t callback, void *user_data);

/**
 * @brief 设置状态变化回调
 * @param callback 回调函数
 * @param user_data 用户数据
 */
void voice_recognition_set_state_callback(voice_state_callback_t callback, void *user_data);

/**
 * @brief 设置命令处理回调
 * @param callback 回调函数（识别到命令后由外部处理AI对话）
 * @param user_data 用户数据
 */
void voice_recognition_set_command_callback(voice_command_callback_t callback, void *user_data);

/**
 * @brief 通知命令处理完成，恢复监听
 * @note 外部处理完命令后调用此函数，让语音模块继续监听
 */
void voice_recognition_command_done(void);

/**
 * @brief 释放资源
 */
void voice_recognition_deinit(void);

#ifdef __cplusplus
}
#endif

#endif // VOICE_RECOGNITION_H
