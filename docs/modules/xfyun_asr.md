# xfyun_asr 模块

## 功能
讯飞实时语音识别，基于WebSocket协议，支持流式识别。

## 音频参数

| 参数 | 值 |
|------|-----|
| 采样率 | 16kHz |
| 位深 | 16bit |
| 声道 | 单声道 |
| 帧大小 | 1280字节（40ms） |

## 状态

| 状态 | 说明 |
|------|------|
| XFYUN_ASR_STATE_IDLE | 空闲 |
| XFYUN_ASR_STATE_CONNECTING | 正在连接 |
| XFYUN_ASR_STATE_CONNECTED | 已连接 |
| XFYUN_ASR_STATE_RECOGNIZING | 识别中 |
| XFYUN_ASR_STATE_CLOSING | 正在关闭 |

## 数据结构

```c
typedef struct {
    const char *app_id;       // 讯飞APPID（必填）
    const char *api_key;      // 讯飞APIKey（必填）
    const char *api_secret;   // 讯飞APISecret（必填）
    const char *language;     // 语言（默认"zh_cn"）
    const char *domain;       // 领域（默认"iat"）
    const char *accent;       // 方言（默认"mandarin"）
    int vad_eos;              // 静音检测时长ms（默认3000）
} xfyun_asr_config_t;
```

## 回调类型

```c
// 识别结果回调
typedef void (*xfyun_asr_result_cb_t)(const char *text, bool is_final, void *user_data);

// 错误回调
typedef void (*xfyun_asr_error_cb_t)(int error_code, const char *error_msg, void *user_data);

// 状态回调
typedef void (*xfyun_asr_state_cb_t)(xfyun_asr_state_t state, void *user_data);
```

## 接口

| 函数 | 说明 |
|------|------|
| `xfyun_asr_get_default_config()` | 获取默认配置 |
| `xfyun_asr_init(config)` | 初始化模块 |
| `xfyun_asr_set_callbacks(result, error, state, data)` | 设置回调 |
| `xfyun_asr_start()` | 开始识别会话 |
| `xfyun_asr_send_audio(pcm_data, data_len)` | 发送音频数据 |
| `xfyun_asr_finish()` | 结束音频发送 |
| `xfyun_asr_stop()` | 停止识别会话 |
| `xfyun_asr_get_state()` | 获取当前状态 |
| `xfyun_asr_is_running()` | 检查是否正在识别 |
| `xfyun_asr_deinit()` | 释放资源 |

## 使用示例

```c
void on_result(const char *text, bool is_final, void *data) {
    printf("识别结果: %s (final=%d)\n", text, is_final);
}

xfyun_asr_config_t cfg = xfyun_asr_get_default_config();
cfg.app_id = "xxx";
cfg.api_key = "xxx";
cfg.api_secret = "xxx";
xfyun_asr_init(&cfg);
xfyun_asr_set_callbacks(on_result, NULL, NULL, NULL);

xfyun_asr_start();
// 循环发送音频
xfyun_asr_send_audio(pcm_data, 1280);
xfyun_asr_finish();  // 结束发送，等待最终结果
```

## 依赖
- esp_websocket_client
- mbedtls
