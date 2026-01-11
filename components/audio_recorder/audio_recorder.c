/**
 * @file audio_recorder.c
 * @brief 通用I2S麦克风录音模块实现
 */

#include "audio_recorder.h"
#include "driver/i2s_std.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string.h>

static const char *TAG = "AUDIO_REC";

// 录音任务配置
#define RECORDER_TASK_STACK_SIZE    4096
#define RECORDER_TASK_PRIORITY      5
#define DMA_BUFFER_COUNT            6
#define DMA_BUFFER_SAMPLES          480    // 必须小于512

// 模块状态
typedef struct {
    i2s_chan_handle_t rx_chan;          // I2S接收通道
    audio_recorder_config_t config;      // 配置参数
    TaskHandle_t task_handle;            // 录音任务句柄
    audio_data_callback_t callback;      // 用户回调
    void *user_data;                     // 用户数据
    bool is_initialized;                 // 是否已初始化
    bool is_running;                     // 是否正在录音
    bool stop_requested;                 // 停止请求标志
} audio_recorder_state_t;

static audio_recorder_state_t s_state = {0};

// 录音任务
static void recorder_task(void *arg)
{
    // 分配DMA读取缓冲区（32位容器，INMP441输出32位数据）
    int32_t *raw_buffer = heap_caps_malloc(DMA_BUFFER_SAMPLES * sizeof(int32_t), MALLOC_CAP_DMA);
    // 转换后的16位缓冲区
    int16_t *pcm_buffer = malloc(DMA_BUFFER_SAMPLES * sizeof(int16_t));

    if (!raw_buffer || !pcm_buffer) {
        ESP_LOGE(TAG, "Failed to allocate audio buffers");
        if (raw_buffer) heap_caps_free(raw_buffer);
        if (pcm_buffer) free(pcm_buffer);
        s_state.is_running = false;
        vTaskDelete(NULL);
        return;
    }

    ESP_LOGI(TAG, "Recorder task started");

    int debug_count = 0;
    while (!s_state.stop_requested) {
        size_t bytes_read = 0;

        // 从I2S读取数据
        esp_err_t ret = i2s_channel_read(s_state.rx_chan, raw_buffer,
                                          DMA_BUFFER_SAMPLES * sizeof(int32_t),
                                          &bytes_read, pdMS_TO_TICKS(100));

        if (ret != ESP_OK) {
            if (ret != ESP_ERR_TIMEOUT) {
                ESP_LOGE(TAG, "I2S read error: %s", esp_err_to_name(ret));
            } else {
                // 超时：通知回调（传入samples=0表示超时）
                if (s_state.callback) {
                    s_state.callback(NULL, 0, s_state.user_data);
                }
            }
            continue;
        }

        if (bytes_read == 0) {
            // 无数据：通知回调
            if (s_state.callback) {
                s_state.callback(NULL, 0, s_state.user_data);
            }
            continue;
        }

        // 调试：每100帧打印一次（约4秒）
        if (++debug_count >= 100) {
            debug_count = 0;
            // 打印前几个样本值
            ESP_LOGI(TAG, "[I2S DEBUG] bytes=%d, raw[0]=%ld, raw[1]=%ld, pcm[0]=%d",
                     (int)bytes_read, (long)raw_buffer[0], (long)raw_buffer[1],
                     (int16_t)(raw_buffer[0] >> 16));
        }

        // 计算实际读取的样本数
        size_t samples_read = bytes_read / sizeof(int32_t);

        // 将32位数据转换为16位
        // INMP441输出24位数据，左对齐在32位容器中，取高16位
        for (size_t i = 0; i < samples_read; i++) {
            pcm_buffer[i] = (int16_t)(raw_buffer[i] >> 16);
        }

        // 调用用户回调
        if (s_state.callback && samples_read > 0) {
            s_state.callback(pcm_buffer, samples_read, s_state.user_data);
        }
    }

    // 清理
    heap_caps_free(raw_buffer);
    free(pcm_buffer);
    s_state.is_running = false;
    ESP_LOGI(TAG, "Recorder task stopped");
    vTaskDelete(NULL);
}

audio_recorder_config_t audio_recorder_get_default_config(void)
{
    audio_recorder_config_t config = {
        .bclk_pin = 4,      // GPIO 4 - SCK
        .ws_pin = 5,        // GPIO 5 - WS
        .data_pin = 6,      // GPIO 6 - SD
        .sample_rate = AUDIO_DEFAULT_SAMPLE_RATE,
        .i2s_port = 0,
    };
    return config;
}

esp_err_t audio_recorder_init(const audio_recorder_config_t *config)
{
    if (s_state.is_initialized) {
        ESP_LOGW(TAG, "Already initialized");
        return ESP_OK;
    }

    // 使用提供的配置或默认配置
    if (config) {
        s_state.config = *config;
    } else {
        s_state.config = audio_recorder_get_default_config();
    }

    ESP_LOGI(TAG, "Initializing I2S microphone (BCLK:%d, WS:%d, DATA:%d, Rate:%luHz)",
             s_state.config.bclk_pin, s_state.config.ws_pin,
             s_state.config.data_pin, s_state.config.sample_rate);

    // 配置I2S通道
    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(
        s_state.config.i2s_port, I2S_ROLE_MASTER);
    chan_cfg.dma_desc_num = DMA_BUFFER_COUNT;
    chan_cfg.dma_frame_num = DMA_BUFFER_SAMPLES;

    esp_err_t ret = i2s_new_channel(&chan_cfg, NULL, &s_state.rx_chan);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to create I2S channel: %s", esp_err_to_name(ret));
        return ret;
    }

    // 配置I2S标准模式（适用于INMP441）
    i2s_std_config_t std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(s_state.config.sample_rate),
        .slot_cfg = I2S_STD_MSB_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_MONO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = s_state.config.bclk_pin,
            .ws = s_state.config.ws_pin,
            .dout = I2S_GPIO_UNUSED,
            .din = s_state.config.data_pin,
            .invert_flags = {
                .mclk_inv = false,
                .bclk_inv = false,
                .ws_inv = false,
            },
        },
    };

    // INMP441配置：L/R接GND时输出左声道数据
    std_cfg.slot_cfg.slot_mask = I2S_STD_SLOT_LEFT;

    ret = i2s_channel_init_std_mode(s_state.rx_chan, &std_cfg);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to init I2S channel: %s", esp_err_to_name(ret));
        i2s_del_channel(s_state.rx_chan);
        s_state.rx_chan = NULL;
        return ret;
    }

    s_state.is_initialized = true;
    ESP_LOGI(TAG, "Audio recorder initialized successfully");
    return ESP_OK;
}

esp_err_t audio_recorder_start(audio_data_callback_t callback, void *user_data)
{
    if (!s_state.is_initialized) {
        ESP_LOGE(TAG, "Not initialized");
        return ESP_ERR_INVALID_STATE;
    }

    if (s_state.is_running) {
        ESP_LOGW(TAG, "Already running");
        return ESP_OK;
    }

    // 保存回调
    s_state.callback = callback;
    s_state.user_data = user_data;
    s_state.stop_requested = false;

    // 启用I2S通道
    esp_err_t ret = i2s_channel_enable(s_state.rx_chan);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to enable I2S channel: %s", esp_err_to_name(ret));
        return ret;
    }

    // 创建录音任务
    s_state.is_running = true;
    BaseType_t task_ret = xTaskCreate(recorder_task, "audio_rec",
                                       RECORDER_TASK_STACK_SIZE, NULL,
                                       RECORDER_TASK_PRIORITY, &s_state.task_handle);
    if (task_ret != pdPASS) {
        ESP_LOGE(TAG, "Failed to create recorder task");
        i2s_channel_disable(s_state.rx_chan);
        s_state.is_running = false;
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Audio recording started");
    return ESP_OK;
}

void audio_recorder_stop(void)
{
    if (!s_state.is_running) {
        return;
    }

    ESP_LOGI(TAG, "Stopping audio recording...");

    // 请求停止任务
    s_state.stop_requested = true;

    // 等待任务结束
    while (s_state.is_running) {
        vTaskDelay(pdMS_TO_TICKS(10));
    }

    // 禁用I2S通道
    if (s_state.rx_chan) {
        i2s_channel_disable(s_state.rx_chan);
    }

    s_state.task_handle = NULL;
    s_state.callback = NULL;
    s_state.user_data = NULL;

    ESP_LOGI(TAG, "Audio recording stopped");
}

esp_err_t audio_recorder_read(int16_t *buffer, size_t buffer_size,
                               size_t *bytes_read, uint32_t timeout_ms)
{
    if (!s_state.is_initialized) {
        ESP_LOGE(TAG, "Not initialized");
        return ESP_ERR_INVALID_STATE;
    }

    if (s_state.is_running) {
        ESP_LOGE(TAG, "Cannot use sync read while callback mode is running");
        return ESP_ERR_INVALID_STATE;
    }

    if (!buffer || buffer_size == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    // 分配临时32位缓冲区
    size_t samples_to_read = buffer_size / sizeof(int16_t);
    int32_t *raw_buffer = malloc(samples_to_read * sizeof(int32_t));
    if (!raw_buffer) {
        ESP_LOGE(TAG, "Failed to allocate temp buffer");
        return ESP_ERR_NO_MEM;
    }

    // 启用I2S通道（如果尚未启用）
    esp_err_t ret = i2s_channel_enable(s_state.rx_chan);
    if (ret != ESP_OK && ret != ESP_ERR_INVALID_STATE) {
        // ESP_ERR_INVALID_STATE表示已经启用，不是错误
        free(raw_buffer);
        return ret;
    }

    // 读取数据
    size_t raw_bytes_read = 0;
    ret = i2s_channel_read(s_state.rx_chan, raw_buffer,
                           samples_to_read * sizeof(int32_t),
                           &raw_bytes_read, pdMS_TO_TICKS(timeout_ms));

    if (ret != ESP_OK) {
        free(raw_buffer);
        if (bytes_read) *bytes_read = 0;
        return ret;
    }

    // 转换为16位
    size_t samples_read = raw_bytes_read / sizeof(int32_t);
    for (size_t i = 0; i < samples_read; i++) {
        buffer[i] = (int16_t)(raw_buffer[i] >> 16);
    }

    free(raw_buffer);

    if (bytes_read) {
        *bytes_read = samples_read * sizeof(int16_t);
    }

    return ESP_OK;
}

bool audio_recorder_is_running(void)
{
    return s_state.is_running;
}

uint32_t audio_recorder_get_sample_rate(void)
{
    return s_state.config.sample_rate;
}

void audio_recorder_deinit(void)
{
    if (!s_state.is_initialized) {
        return;
    }

    // 先停止录音
    audio_recorder_stop();

    // 删除I2S通道
    if (s_state.rx_chan) {
        i2s_del_channel(s_state.rx_chan);
        s_state.rx_chan = NULL;
    }

    s_state.is_initialized = false;
    ESP_LOGI(TAG, "Audio recorder deinitialized");
}
