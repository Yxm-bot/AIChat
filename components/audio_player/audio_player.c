/**
 * @file audio_player.c
 * @brief 通用I2S音频播放模块实现
 */

#include "audio_player.h"
#include "driver/i2s_std.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string.h>

static const char *TAG = "AUDIO_PLAYER";

// DMA缓冲配置
#define DMA_BUFFER_COUNT    6
#define DMA_BUFFER_SAMPLES  480

// 模块状态
typedef struct {
    i2s_chan_handle_t tx_chan;          // I2S发送通道
    audio_player_config_t config;        // 配置参数
    uint8_t volume;                      // 音量 0-100
    bool is_initialized;                 // 是否已初始化
    bool is_playing;                     // 是否正在播放
} audio_player_state_t;

static audio_player_state_t s_state = {
    .volume = 100,  // 默认最大音量
};

audio_player_config_t audio_player_get_default_config(void)
{
    audio_player_config_t config = {
        .bclk_pin = AUDIO_PLAYER_DEFAULT_BCLK_PIN,
        .ws_pin = AUDIO_PLAYER_DEFAULT_WS_PIN,
        .dout_pin = AUDIO_PLAYER_DEFAULT_DOUT_PIN,
        .sample_rate = AUDIO_PLAYER_DEFAULT_SAMPLE_RATE,
        .i2s_port = 1,  // 使用I2S1，I2S0留给麦克风
    };
    return config;
}

esp_err_t audio_player_init(const audio_player_config_t *config)
{
    if (s_state.is_initialized) {
        ESP_LOGW(TAG, "Already initialized");
        return ESP_OK;
    }

    // 使用提供的配置或默认配置
    if (config) {
        s_state.config = *config;
    } else {
        s_state.config = audio_player_get_default_config();
    }

    ESP_LOGI(TAG, "Initializing I2S speaker (BCLK:%d, WS:%d, DOUT:%d, Rate:%luHz)",
             s_state.config.bclk_pin, s_state.config.ws_pin,
             s_state.config.dout_pin, s_state.config.sample_rate);

    // 配置I2S通道
    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(
        s_state.config.i2s_port, I2S_ROLE_MASTER);
    chan_cfg.dma_desc_num = DMA_BUFFER_COUNT;
    chan_cfg.dma_frame_num = DMA_BUFFER_SAMPLES;

    esp_err_t ret = i2s_new_channel(&chan_cfg, &s_state.tx_chan, NULL);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to create I2S channel: %s", esp_err_to_name(ret));
        return ret;
    }

    // 配置I2S标准模式（适用于MAX98357A）
    i2s_std_config_t std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(s_state.config.sample_rate),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = s_state.config.bclk_pin,
            .ws = s_state.config.ws_pin,
            .dout = s_state.config.dout_pin,
            .din = I2S_GPIO_UNUSED,
            .invert_flags = {
                .mclk_inv = false,
                .bclk_inv = false,
                .ws_inv = false,
            },
        },
    };

    ret = i2s_channel_init_std_mode(s_state.tx_chan, &std_cfg);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to init I2S channel: %s", esp_err_to_name(ret));
        i2s_del_channel(s_state.tx_chan);
        s_state.tx_chan = NULL;
        return ret;
    }

    s_state.is_initialized = true;
    ESP_LOGI(TAG, "Audio player initialized successfully");
    return ESP_OK;
}

esp_err_t audio_player_write(const int16_t *data, size_t samples, uint32_t timeout_ms)
{
    if (!s_state.is_initialized) {
        ESP_LOGE(TAG, "Not initialized");
        return ESP_ERR_INVALID_STATE;
    }

    if (!data || samples == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    // 启用I2S通道（如果尚未启用）
    if (!s_state.is_playing) {
        esp_err_t ret = i2s_channel_enable(s_state.tx_chan);
        if (ret != ESP_OK && ret != ESP_ERR_INVALID_STATE) {
            ESP_LOGE(TAG, "Failed to enable I2S channel: %s", esp_err_to_name(ret));
            return ret;
        }
        s_state.is_playing = true;
    }

    size_t bytes_written = 0;
    size_t total_bytes = samples * sizeof(int16_t);

    // 如果音量不是100%，需要调整数据
    if (s_state.volume < 100) {
        // 分配临时缓冲区进行音量调整
        int16_t *adj_buffer = malloc(total_bytes);
        if (!adj_buffer) {
            ESP_LOGE(TAG, "Failed to allocate volume adjustment buffer");
            return ESP_ERR_NO_MEM;
        }

        // 应用音量
        for (size_t i = 0; i < samples; i++) {
            adj_buffer[i] = (int16_t)((int32_t)data[i] * s_state.volume / 100);
        }

        esp_err_t ret = i2s_channel_write(s_state.tx_chan, adj_buffer, total_bytes,
                                           &bytes_written, pdMS_TO_TICKS(timeout_ms));
        free(adj_buffer);

        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "I2S write error: %s", esp_err_to_name(ret));
            return ret;
        }
    } else {
        // 音量100%，直接写入
        esp_err_t ret = i2s_channel_write(s_state.tx_chan, data, total_bytes,
                                           &bytes_written, pdMS_TO_TICKS(timeout_ms));
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "I2S write error: %s", esp_err_to_name(ret));
            return ret;
        }
    }

    return ESP_OK;
}

esp_err_t audio_player_play(const int16_t *data, size_t samples)
{
    if (!s_state.is_initialized) {
        ESP_LOGE(TAG, "Not initialized");
        return ESP_ERR_INVALID_STATE;
    }

    if (!data || samples == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    // 分块写入，避免超时
    const size_t chunk_samples = DMA_BUFFER_SAMPLES * 2;
    size_t remaining = samples;
    const int16_t *ptr = data;

    while (remaining > 0) {
        size_t to_write = (remaining > chunk_samples) ? chunk_samples : remaining;
        esp_err_t ret = audio_player_write(ptr, to_write, 1000);
        if (ret != ESP_OK) {
            return ret;
        }
        ptr += to_write;
        remaining -= to_write;
    }

    return ESP_OK;
}

void audio_player_stop(void)
{
    if (!s_state.is_initialized || !s_state.is_playing) {
        return;
    }

    ESP_LOGI(TAG, "Stopping audio playback");

    // 禁用I2S通道
    i2s_channel_disable(s_state.tx_chan);
    s_state.is_playing = false;
}

bool audio_player_is_playing(void)
{
    return s_state.is_playing;
}

void audio_player_set_volume(uint8_t volume)
{
    if (volume > 100) {
        volume = 100;
    }
    s_state.volume = volume;
    ESP_LOGI(TAG, "Volume set to %d%%", volume);
}

uint8_t audio_player_get_volume(void)
{
    return s_state.volume;
}

uint32_t audio_player_get_sample_rate(void)
{
    return s_state.config.sample_rate;
}

void audio_player_deinit(void)
{
    if (!s_state.is_initialized) {
        return;
    }

    // 先停止播放
    audio_player_stop();

    // 删除I2S通道
    if (s_state.tx_chan) {
        i2s_del_channel(s_state.tx_chan);
        s_state.tx_chan = NULL;
    }

    s_state.is_initialized = false;
    ESP_LOGI(TAG, "Audio player deinitialized");
}
