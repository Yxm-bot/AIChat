/**
 * @file xfyun_tts.h
 * @brief 讯飞TTS语音合成模块接口
 *
 * 使用讯飞WebSocket API进行文字转语音合成
 */

#ifndef XFYUN_TTS_H
#define XFYUN_TTS_H

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief TTS播放完成回调
 * @param success 是否成功
 * @param user_data 用户数据
 */
typedef void (*xfyun_tts_done_cb_t)(bool success, void *user_data);

/**
 * @brief TTS配置结构体
 */
typedef struct {
    const char *app_id;         ///< 讯飞APP ID
    const char *api_key;        ///< 讯飞API Key
    const char *api_secret;     ///< 讯飞API Secret
    const char *voice_name;     ///< 发音人名称（默认"xiaoyan"）
    int speed;                  ///< 语速 0-100（默认50）
    int volume;                 ///< 音量 0-100（默认50）
    int pitch;                  ///< 音高 0-100（默认50）
} xfyun_tts_config_t;

/**
 * @brief 获取默认配置
 * @return 默认配置结构体
 */
xfyun_tts_config_t xfyun_tts_get_default_config(void);

/**
 * @brief 初始化TTS模块
 * @param config 配置参数
 * @return ESP_OK成功，其他失败
 */
esp_err_t xfyun_tts_init(const xfyun_tts_config_t *config);

/**
 * @brief 合成并播放语音（阻塞）
 * @param text 要合成的文本
 * @return ESP_OK成功，其他失败
 */
esp_err_t xfyun_tts_speak(const char *text);

/**
 * @brief 合成并播放语音（非阻塞）
 * @param text 要合成的文本
 * @param done_cb 完成回调
 * @param user_data 用户数据
 * @return ESP_OK成功，其他失败
 */
esp_err_t xfyun_tts_speak_async(const char *text, xfyun_tts_done_cb_t done_cb, void *user_data);

/**
 * @brief 停止播放
 */
void xfyun_tts_stop(void);

/**
 * @brief 检查是否正在播放
 * @return true正在播放，false未播放
 */
bool xfyun_tts_is_speaking(void);

/**
 * @brief 等待播放完成
 * @param timeout_ms 超时时间（毫秒），0表示无限等待
 * @return ESP_OK播放完成，ESP_ERR_TIMEOUT超时
 */
esp_err_t xfyun_tts_wait_done(uint32_t timeout_ms);

/**
 * @brief 释放TTS资源
 */
void xfyun_tts_deinit(void);

#ifdef __cplusplus
}
#endif

#endif // XFYUN_TTS_H
