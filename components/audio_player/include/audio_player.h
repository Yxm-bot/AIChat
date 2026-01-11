/**
 * @file audio_player.h
 * @brief 通用I2S音频播放模块接口
 *
 * 支持MAX98357A等I2S功放芯片
 */

#ifndef AUDIO_PLAYER_H
#define AUDIO_PLAYER_H

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

// 默认音频参数
#define AUDIO_PLAYER_DEFAULT_SAMPLE_RATE    16000   // 16kHz采样率
#define AUDIO_PLAYER_DEFAULT_BITS           16      // 16位采样
#define AUDIO_PLAYER_DEFAULT_CHANNELS       1       // 单声道

// 默认GPIO配置 (MAX98357A)
#define AUDIO_PLAYER_DEFAULT_BCLK_PIN       15
#define AUDIO_PLAYER_DEFAULT_WS_PIN         16
#define AUDIO_PLAYER_DEFAULT_DOUT_PIN       17

/**
 * @brief 音频播放器配置结构体
 */
typedef struct {
    int bclk_pin;           ///< BCLK引脚 (默认GPIO 15)
    int ws_pin;             ///< WS/LRC引脚 (默认GPIO 16)
    int dout_pin;           ///< DOUT引脚 (默认GPIO 17)
    uint32_t sample_rate;   ///< 采样率 (默认16000Hz)
    int i2s_port;           ///< I2S端口号 (默认1，避免与麦克风冲突)
} audio_player_config_t;

/**
 * @brief 获取默认配置
 * @return 默认配置结构体
 */
audio_player_config_t audio_player_get_default_config(void);

/**
 * @brief 初始化音频播放器
 * @param config 配置参数，传NULL使用默认配置
 * @return ESP_OK成功，其他失败
 */
esp_err_t audio_player_init(const audio_player_config_t *config);

/**
 * @brief 写入音频数据（阻塞）
 * @param data PCM音频数据（16位有符号）
 * @param samples 样本数量
 * @param timeout_ms 超时时间（毫秒）
 * @return ESP_OK成功，其他失败
 */
esp_err_t audio_player_write(const int16_t *data, size_t samples, uint32_t timeout_ms);

/**
 * @brief 播放完整音频缓冲区
 * @param data PCM音频数据
 * @param samples 样本数量
 * @return ESP_OK成功，其他失败
 */
esp_err_t audio_player_play(const int16_t *data, size_t samples);

/**
 * @brief 停止播放
 */
void audio_player_stop(void);

/**
 * @brief 检查是否正在播放
 * @return true正在播放，false未播放
 */
bool audio_player_is_playing(void);

/**
 * @brief 设置音量
 * @param volume 音量值 0-100
 */
void audio_player_set_volume(uint8_t volume);

/**
 * @brief 获取当前音量
 * @return 音量值 0-100
 */
uint8_t audio_player_get_volume(void);

/**
 * @brief 获取采样率
 * @return 采样率
 */
uint32_t audio_player_get_sample_rate(void);

/**
 * @brief 释放资源
 */
void audio_player_deinit(void);

#ifdef __cplusplus
}
#endif

#endif // AUDIO_PLAYER_H
