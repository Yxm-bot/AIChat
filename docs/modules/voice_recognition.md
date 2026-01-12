# voice_recognition 模块

## 功能
语音识别主控模块，整合麦克风录音、讯飞ASR、唤醒词检测、VAD静音检测。

## 状态机

```
IDLE → WAKEUP → LISTENING → RECOGNIZING → PROCESSING → RESPONDING
  ↑                                              |
  └──────────────────────────────────────────────┘
```

| 状态 | 说明 |
|------|------|
| VOICE_STATE_IDLE | 空闲，等待唤醒词 |
| VOICE_STATE_WAKEUP | 唤醒成功，准备接收命令 |
| VOICE_STATE_LISTENING | 录音中 |
| VOICE_STATE_RECOGNIZING | 等待识别结果 |
| VOICE_STATE_PROCESSING | 处理命令中 |
| VOICE_STATE_RESPONDING | 回复中 |

## 数据结构

```c
typedef struct {
    const char *xfyun_app_id;       // 讯飞APPID（必填）
    const char *xfyun_api_key;      // 讯飞APIKey（必填）
    const char *xfyun_api_secret;   // 讯飞APISecret（必填）
    const char *wake_word;          // 唤醒词（默认"小爱同学"）
    const char *exit_word;          // 退出词（默认"关闭对话"）
    int vad_threshold;              // VAD阈值（默认5000）
    int vad_silence_duration_ms;    // 静音触发时长（默认1500ms）
    int wake_timeout_ms;            // 唤醒超时（默认120000ms）
    int mic_bclk_pin;               // 麦克风BCLK引脚
    int mic_ws_pin;                 // 麦克风WS引脚
    int mic_data_pin;               // 麦克风DATA引脚
} voice_recognition_config_t;
```

## 回调类型

```c
// 识别结果回调
typedef void (*voice_result_callback_t)(const char *text, bool is_wake_word, void *user_data);

// 状态变化回调
typedef void (*voice_state_callback_t)(voice_state_t state, void *user_data);

// 命令处理回调（外部处理AI对话）
typedef void (*voice_command_callback_t)(const char *command_text, void *user_data);
```

## 接口

| 函数 | 说明 |
|------|------|
| `voice_recognition_get_default_config()` | 获取默认配置 |
| `voice_recognition_init(config)` | 初始化模块 |
| `voice_recognition_start()` | 启动识别 |
| `voice_recognition_stop()` | 停止识别 |
| `voice_recognition_trigger_wakeup()` | 手动触发唤醒 |
| `voice_recognition_exit_wakeup()` | 手动退出唤醒 |
| `voice_recognition_get_state()` | 获取当前状态 |
| `voice_recognition_set_result_callback(cb, data)` | 设置结果回调 |
| `voice_recognition_set_state_callback(cb, data)` | 设置状态回调 |
| `voice_recognition_set_command_callback(cb, data)` | 设置命令回调 |
| `voice_recognition_command_done()` | 通知命令处理完成 |
| `voice_recognition_deinit()` | 释放资源 |

## 使用示例

```c
// 状态回调（处理UI显示）
void on_state(voice_state_t state, void *data) {
    if (state == VOICE_STATE_IDLE) display_centered("等待唤醒...");
}

// 命令回调（处理AI对话）
void on_command(const char *text, void *data) {
    chat_service_send(text, &response);
    xfyun_tts_speak(response.full_response);
    voice_recognition_command_done();  // 必须调用
}

// 初始化
voice_recognition_config_t cfg = voice_recognition_get_default_config();
cfg.xfyun_app_id = "xxx";
cfg.xfyun_api_key = "xxx";
cfg.xfyun_api_secret = "xxx";
voice_recognition_init(&cfg);
voice_recognition_set_state_callback(on_state, NULL);
voice_recognition_set_command_callback(on_command, NULL);
voice_recognition_start();
```

## 依赖
- audio_recorder
- xfyun_asr
- xfyun_tts
