/**
 * @file audio_recorder.h
 * @brief 通用I2S麦克风录音模块
 *
 * 支持INMP441等I2S数字麦克风，可独立移植到其他项目
 * 通过回调函数传递音频数据，不依赖项目特定代码
 */

#ifndef AUDIO_RECORDER_H
#define AUDIO_RECORDER_H

#include "esp_err.h"
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// 默认音频参数
#define AUDIO_DEFAULT_SAMPLE_RATE   16000   // 采样率16kHz（语音识别标准）
#define AUDIO_DEFAULT_BITS          16      // 16位采样
#define AUDIO_DEFAULT_CHANNELS      1       // 单声道

// 每帧时长和大小（40ms一帧，常用于语音识别）
#define AUDIO_FRAME_DURATION_MS     40
#define AUDIO_FRAME_SAMPLES         (AUDIO_DEFAULT_SAMPLE_RATE * AUDIO_FRAME_DURATION_MS / 1000)  // 640样本
#define AUDIO_FRAME_BYTES           (AUDIO_FRAME_SAMPLES * sizeof(int16_t))  // 1280字节

// I2S配置结构体
typedef struct {
    int bclk_pin;           // 位时钟引脚 (SCK/BCLK)
    int ws_pin;             // 字选择引脚 (WS/LRCK)
    int data_pin;           // 数据引脚 (SD/DOUT)
    uint32_t sample_rate;   // 采样率（默认16000）
    int i2s_port;           // I2S端口号（默认0）
} audio_recorder_config_t;

// 音频数据回调函数类型
// @param data: PCM音频数据（16位有符号）
// @param samples: 样本数量
// @param user_data: 用户自定义数据
typedef void (*audio_data_callback_t)(const int16_t *data, size_t samples, void *user_data);

/**
 * @brief 获取默认配置
 * @return 默认配置结构体
 */
audio_recorder_config_t audio_recorder_get_default_config(void);

/**
 * @brief 初始化录音模块
 * @param config 配置参数，传NULL使用默认配置
 * @return ESP_OK成功，其他失败
 */
esp_err_t audio_recorder_init(const audio_recorder_config_t *config);

/**
 * @brief 启动录音（回调模式）
 *
 * 启动后会创建后台任务持续读取音频，通过回调函数传递数据
 *
 * @param callback 音频数据回调函数
 * @param user_data 传递给回调的用户数据
 * @return ESP_OK成功，其他失败
 */
esp_err_t audio_recorder_start(audio_data_callback_t callback, void *user_data);

/**
 * @brief 停止录音
 */
void audio_recorder_stop(void);

/**
 * @brief 同步读取一帧音频（阻塞模式）
 *
 * 用于不使用回调的场景，直接读取音频数据
 *
 * @param buffer 输出缓冲区
 * @param buffer_size 缓冲区大小（字节）
 * @param bytes_read 实际读取的字节数
 * @param timeout_ms 超时时间（毫秒）
 * @return ESP_OK成功，ESP_ERR_TIMEOUT超时，其他失败
 */
esp_err_t audio_recorder_read(int16_t *buffer, size_t buffer_size,
                               size_t *bytes_read, uint32_t timeout_ms);

/**
 * @brief 检查是否正在录音
 * @return true正在录音，false未录音
 */
bool audio_recorder_is_running(void);

/**
 * @brief 获取当前采样率
 * @return 采样率（Hz）
 */
uint32_t audio_recorder_get_sample_rate(void);

/**
 * @brief 释放录音模块资源
 */
void audio_recorder_deinit(void);

#ifdef __cplusplus
}
#endif

#endif // AUDIO_RECORDER_H
