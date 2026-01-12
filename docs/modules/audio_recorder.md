# audio_recorder 模块

## 功能
I2S数字麦克风录音，支持INMP441等I2S麦克风。

## 音频参数

| 参数 | 默认值 |
|------|--------|
| 采样率 | 16kHz |
| 位深 | 16bit |
| 声道 | 单声道 |
| 帧时长 | 40ms |
| 帧大小 | 1280字节（640样本） |

## 数据结构

```c
typedef struct {
    int bclk_pin;           // 位时钟引脚 (SCK/BCLK)
    int ws_pin;             // 字选择引脚 (WS/LRCK)
    int data_pin;           // 数据引脚 (SD/DOUT)
    uint32_t sample_rate;   // 采样率（默认16000）
    int i2s_port;           // I2S端口号（默认0）
} audio_recorder_config_t;

// 音频数据回调
typedef void (*audio_data_callback_t)(const int16_t *data, size_t samples, void *user_data);
```

## 接口

| 函数 | 说明 |
|------|------|
| `audio_recorder_get_default_config()` | 获取默认配置 |
| `audio_recorder_init(config)` | 初始化模块 |
| `audio_recorder_start(callback, user_data)` | 启动录音（回调模式） |
| `audio_recorder_stop()` | 停止录音 |
| `audio_recorder_read(buffer, size, bytes_read, timeout)` | 同步读取（阻塞模式） |
| `audio_recorder_is_running()` | 检查是否正在录音 |
| `audio_recorder_get_sample_rate()` | 获取采样率 |
| `audio_recorder_deinit()` | 释放资源 |

## INMP441接线

| INMP441 | ESP32-S3 |
|---------|----------|
| VDD | 3.3V |
| GND | GND |
| SCK | GPIO 1 |
| WS | GPIO 2 |
| SD | GPIO 3 |
| L/R | GND（左声道） |

## 使用示例

```c
// 回调模式
void on_audio(const int16_t *data, size_t samples, void *user_data) {
    // 处理音频数据
    xfyun_asr_send_audio(data, samples * sizeof(int16_t));
}

audio_recorder_config_t cfg = audio_recorder_get_default_config();
cfg.bclk_pin = 1;
cfg.ws_pin = 2;
cfg.data_pin = 3;
audio_recorder_init(&cfg);
audio_recorder_start(on_audio, NULL);

// 阻塞模式
int16_t buffer[640];
size_t bytes_read;
audio_recorder_read(buffer, sizeof(buffer), &bytes_read, 1000);
```

## 依赖
- driver/i2s
