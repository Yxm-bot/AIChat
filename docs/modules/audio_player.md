# audio_player 模块

## 功能
I2S音频播放，支持MAX98357A等I2S功放芯片。

## 音频参数

| 参数 | 默认值 |
|------|--------|
| 采样率 | 16kHz |
| 位深 | 16bit |
| 声道 | 单声道 |

## 数据结构

```c
typedef struct {
    int bclk_pin;           // BCLK引脚（默认GPIO 15）
    int ws_pin;             // WS/LRC引脚（默认GPIO 16）
    int dout_pin;           // DOUT引脚（默认GPIO 17）
    uint32_t sample_rate;   // 采样率（默认16000）
    int i2s_port;           // I2S端口号（默认1）
} audio_player_config_t;
```

## 接口

| 函数 | 说明 |
|------|------|
| `audio_player_get_default_config()` | 获取默认配置 |
| `audio_player_init(config)` | 初始化播放器 |
| `audio_player_write(data, samples, timeout)` | 写入音频数据（阻塞） |
| `audio_player_play(data, samples)` | 播放完整音频 |
| `audio_player_stop()` | 停止播放 |
| `audio_player_is_playing()` | 检查是否正在播放 |
| `audio_player_set_volume(volume)` | 设置音量（0-100） |
| `audio_player_get_volume()` | 获取当前音量 |
| `audio_player_get_sample_rate()` | 获取采样率 |
| `audio_player_deinit()` | 释放资源 |

## MAX98357A接线

| MAX98357A | ESP32-S3 |
|-----------|----------|
| VIN | 3.3V |
| GND | GND |
| BCLK | GPIO 15 |
| LRC | GPIO 16 |
| DIN | GPIO 17 |

## 使用示例

```c
audio_player_config_t cfg = audio_player_get_default_config();
audio_player_init(&cfg);
audio_player_set_volume(80);

// 播放PCM数据
int16_t pcm_data[1024];
audio_player_play(pcm_data, 1024);
```

## 依赖
- driver/i2s
