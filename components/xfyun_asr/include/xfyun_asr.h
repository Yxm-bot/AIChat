/**
 * @file xfyun_asr.h
 * @brief 讯飞实时语音识别API封装
 *
 * 基于WebSocket协议的讯飞语音听写服务
 * 支持实时流式识别，可独立移植到其他项目
 */

#ifndef XFYUN_ASR_H
#define XFYUN_ASR_H

#include "esp_err.h"
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// 讯飞API地址
#define XFYUN_ASR_HOST      "iat-api.xfyun.cn"
#define XFYUN_ASR_PATH      "/v2/iat"

// 音频参数（讯飞要求）
#define XFYUN_AUDIO_SAMPLE_RATE     16000   // 采样率16kHz
#define XFYUN_AUDIO_BITS            16      // 16位
#define XFYUN_AUDIO_FRAME_SIZE      1280    // 每帧字节数（40ms）

// 配置结构体
typedef struct {
    const char *app_id;         // 讯飞APPID
    const char *api_key;        // 讯飞APIKey
    const char *api_secret;     // 讯飞APISecret
    const char *language;       // 语言（默认"zh_cn"）
    const char *domain;         // 领域（默认"iat"）
    const char *accent;         // 方言（默认"mandarin"普通话）
    int vad_eos;                // 静音检测时长ms（默认3000）
} xfyun_asr_config_t;

// 识别结果回调
// @param text: 识别出的文本
// @param is_final: 是否为最终结果（false为中间结果）
// @param user_data: 用户数据
typedef void (*xfyun_asr_result_cb_t)(const char *text, bool is_final, void *user_data);

// 错误回调
// @param error_code: 错误码
// @param error_msg: 错误信息
// @param user_data: 用户数据
typedef void (*xfyun_asr_error_cb_t)(int error_code, const char *error_msg, void *user_data);

// 状态变化回调
typedef enum {
    XFYUN_ASR_STATE_IDLE,           // 空闲
    XFYUN_ASR_STATE_CONNECTING,     // 正在连接
    XFYUN_ASR_STATE_CONNECTED,      // 已连接
    XFYUN_ASR_STATE_RECOGNIZING,    // 识别中
    XFYUN_ASR_STATE_CLOSING,        // 正在关闭
} xfyun_asr_state_t;

typedef void (*xfyun_asr_state_cb_t)(xfyun_asr_state_t state, void *user_data);

/**
 * @brief 获取默认配置
 * @return 默认配置（语言、领域等使用默认值）
 */
xfyun_asr_config_t xfyun_asr_get_default_config(void);

/**
 * @brief 初始化讯飞ASR模块
 * @param config 配置参数（app_id、api_key、api_secret必填）
 * @return ESP_OK成功
 */
esp_err_t xfyun_asr_init(const xfyun_asr_config_t *config);

/**
 * @brief 设置回调函数
 * @param result_cb 识别结果回调
 * @param error_cb 错误回调
 * @param state_cb 状态变化回调（可选，传NULL忽略）
 * @param user_data 用户数据
 */
void xfyun_asr_set_callbacks(xfyun_asr_result_cb_t result_cb,
                              xfyun_asr_error_cb_t error_cb,
                              xfyun_asr_state_cb_t state_cb,
                              void *user_data);

/**
 * @brief 开始识别会话（连接WebSocket）
 * @return ESP_OK成功
 */
esp_err_t xfyun_asr_start(void);

/**
 * @brief 发送音频数据
 *
 * 音频格式：PCM 16kHz/16bit/单声道
 * 建议每40ms发送一帧（1280字节）
 *
 * @param pcm_data PCM音频数据
 * @param data_len 数据长度（字节）
 * @return ESP_OK成功
 */
esp_err_t xfyun_asr_send_audio(const int16_t *pcm_data, size_t data_len);

/**
 * @brief 结束音频发送，等待最终结果
 * @return ESP_OK成功
 */
esp_err_t xfyun_asr_finish(void);

/**
 * @brief 停止识别会话（断开WebSocket）
 */
void xfyun_asr_stop(void);

/**
 * @brief 获取当前状态
 * @return 当前状态
 */
xfyun_asr_state_t xfyun_asr_get_state(void);

/**
 * @brief 检查是否正在识别
 * @return true正在识别
 */
bool xfyun_asr_is_running(void);

/**
 * @brief 释放资源
 */
void xfyun_asr_deinit(void);

#ifdef __cplusplus
}
#endif

#endif // XFYUN_ASR_H
