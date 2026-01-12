# xfyun_tts 模块

## 功能
讯飞文字转语音（TTS），基于WebSocket协议，支持多种发音人。

## 数据结构

```c
typedef struct {
    const char *app_id;       // 讯飞APP ID（必填）
    const char *api_key;      // 讯飞API Key（必填）
    const char *api_secret;   // 讯飞API Secret（必填）
    const char *voice_name;   // 发音人（默认"xiaoyan"）
    int speed;                // 语速 0-100（默认50）
    int volume;               // 音量 0-100（默认50）
    int pitch;                // 音高 0-100（默认50）
} xfyun_tts_config_t;
```

## 常用发音人

| 名称 | 说明 |
|------|------|
| xiaoyan | 讯飞小燕（女声） |
| aisjiuxu | 讯飞许久（男声） |
| aisxping | 讯飞小萍（女声） |
| aisjinger | 讯飞小婧（女声） |

## 接口

| 函数 | 说明 |
|------|------|
| `xfyun_tts_get_default_config()` | 获取默认配置 |
| `xfyun_tts_init(config)` | 初始化模块 |
| `xfyun_tts_speak(text)` | 合成并播放（阻塞） |
| `xfyun_tts_speak_async(text, callback, data)` | 合成并播放（非阻塞） |
| `xfyun_tts_stop()` | 停止播放 |
| `xfyun_tts_is_speaking()` | 检查是否正在播放 |
| `xfyun_tts_wait_done(timeout_ms)` | 等待播放完成 |
| `xfyun_tts_deinit()` | 释放资源 |

## 使用示例

```c
xfyun_tts_config_t cfg = xfyun_tts_get_default_config();
cfg.app_id = "xxx";
cfg.api_key = "xxx";
cfg.api_secret = "xxx";
cfg.voice_name = "xiaoyan";
cfg.speed = 50;
cfg.volume = 80;
xfyun_tts_init(&cfg);

// 阻塞播放
xfyun_tts_speak("你好，我是AI助手");

// 非阻塞播放
xfyun_tts_speak_async("正在处理", NULL, NULL);
// ... 做其他事情
xfyun_tts_wait_done(10000);
```

## 依赖
- esp_websocket_client
- audio_player
- mbedtls
