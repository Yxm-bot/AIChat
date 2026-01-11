/**
 * @file voice_recognition.c
 * @brief 语音识别主模块实现
 */

#include "voice_recognition.h"
#include "audio_recorder.h"
#include "xfyun_asr.h"
#include "xfyun_tts.h"
#include "display.h"
#include "chat_service.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include <string.h>
#include <math.h>

static const char *TAG = "VOICE_REC";

// 任务配置
#define VOICE_TASK_STACK_SIZE   8192
#define VOICE_TASK_PRIORITY     4

// 默认参数
#define DEFAULT_VAD_THRESHOLD           5000    // 提高阈值，避免底噪误触发
#define DEFAULT_VAD_SILENCE_MS          1500
#define DEFAULT_WAKE_TIMEOUT_MS         120000   // 2分钟超时
#define DEFAULT_WAKE_WORD               "小爱同学"
#define DEFAULT_EXIT_WORD               "关闭对话"

// 内部状态
typedef struct {
    voice_recognition_config_t config;
    voice_state_t state;
    TaskHandle_t task_handle;
    SemaphoreHandle_t mutex;

    voice_result_callback_t result_cb;
    void *result_user_data;
    voice_state_callback_t state_cb;
    void *state_user_data;

    bool is_initialized;
    bool is_running;
    bool stop_requested;

    // VAD状态
    int silence_count;          // 连续静音帧计数
    int speech_count;           // 连续语音帧计数
    bool is_speaking;           // 是否正在说话
    int startup_skip_count;     // 启动跳过计数（避免I2S启动噪音误判）

    // 识别结果缓存
    char last_result[512];
    bool result_is_final;

    // 唤醒后超时计时
    uint32_t wakeup_time;

    // 异步停止ASR请求（避免在回调中直接停止WebSocket）
    bool asr_stop_requested;
    voice_state_t pending_state;

    // ASR重启请求（当收到final结果后需要重启会话）
    bool asr_restart_requested;

    // 异步命令处理（避免在WebSocket回调中执行耗时操作）
    bool command_pending;
    char pending_command[512];

    // 异步TTS播放请求
    bool tts_pending;
    char tts_text[256];
} voice_recognition_state_t;

static voice_recognition_state_t s_voice = {0};

// 前向声明
static void voice_task(void *arg);
static void set_state(voice_state_t new_state);
static int16_t calculate_audio_energy(const int16_t *data, size_t samples);
static bool check_wake_word(const char *text);
static bool check_exit_word(const char *text);
static void on_asr_result(const char *text, bool is_final, void *user_data);
static void on_asr_error(int error_code, const char *error_msg, void *user_data);
static void on_audio_data(const int16_t *data, size_t samples, void *user_data);
static void process_command(const char *text);

// 设置状态
static void set_state(voice_state_t new_state)
{
    if (s_voice.state != new_state) {
        ESP_LOGI(TAG, "State: %d -> %d", s_voice.state, new_state);
        s_voice.state = new_state;

        // 更新显示
        switch (new_state) {
            case VOICE_STATE_IDLE:
                display_centered("等待唤醒...");
                break;
            case VOICE_STATE_WAKEUP:
                display_centered("我在听...");
                break;
            case VOICE_STATE_LISTENING:
                display_centered("请说话...");
                break;
            case VOICE_STATE_RECOGNIZING:
                display_centered("识别中...");
                break;
            case VOICE_STATE_PROCESSING:
                display_centered("思考中...");
                break;
            case VOICE_STATE_RESPONDING:
                // 显示由chat_service处理
                break;
        }

        // 回调通知
        if (s_voice.state_cb) {
            s_voice.state_cb(new_state, s_voice.state_user_data);
        }
    }
}

// 计算音频能量（用于VAD）
static int16_t calculate_audio_energy(const int16_t *data, size_t samples)
{
    if (!data || samples == 0) return 0;

    int64_t sum = 0;
    for (size_t i = 0; i < samples; i++) {
        sum += abs(data[i]);
    }
    return (int16_t)(sum / samples);
}

// 检查唤醒词
static bool check_wake_word(const char *text)
{
    if (!text) return false;
    return strstr(text, s_voice.config.wake_word) != NULL;
}

// 检查退出词
static bool check_exit_word(const char *text)
{
    if (!text) return false;
    return strstr(text, s_voice.config.exit_word) != NULL;
}

// ASR结果回调
static void on_asr_result(const char *text, bool is_final, void *user_data)
{
    // 如果text为空但is_final，仍需处理（重启ASR）
    if (!text) text = "";

    if (strlen(text) > 0) {
        ESP_LOGI(TAG, "ASR result: %s (final=%d)", text, is_final);
    } else if (is_final) {
        ESP_LOGI(TAG, "ASR result: (empty) (final=%d)", is_final);
    } else {
        return;  // 非final的空结果，忽略
    }

    // 保存结果
    strncpy(s_voice.last_result, text, sizeof(s_voice.last_result) - 1);
    s_voice.result_is_final = is_final;

    // 根据当前状态处理
    if (s_voice.state == VOICE_STATE_IDLE) {
        // 空闲状态：检测唤醒词
        if (check_wake_word(text)) {
            ESP_LOGI(TAG, "Wake word detected!");
            // 设置异步停止请求（不能在WebSocket回调中直接停止）
            s_voice.asr_stop_requested = true;
            s_voice.pending_state = VOICE_STATE_WAKEUP;
            s_voice.wakeup_time = xTaskGetTickCount();
            // TTS播放提示
            strncpy(s_voice.tts_text, "我在，请说话", sizeof(s_voice.tts_text) - 1);
            s_voice.tts_pending = true;
        } else if (is_final) {
            // IDLE状态收到final结果但不是唤醒词，需要重启ASR会话
            // （讯飞ASR返回final后会自动关闭会话）
            ESP_LOGI(TAG, "Final result in IDLE (not wake word), restart ASR");
            s_voice.asr_restart_requested = true;
        }
    } else if (s_voice.state == VOICE_STATE_WAKEUP ||
               s_voice.state == VOICE_STATE_LISTENING ||
               s_voice.state == VOICE_STATE_RECOGNIZING) {
        // 唤醒/监听/识别状态：检测退出词或处理命令
        if (check_exit_word(text)) {
            ESP_LOGI(TAG, "Exit word detected!");
            // 设置异步停止请求
            s_voice.asr_stop_requested = true;
            s_voice.pending_state = VOICE_STATE_IDLE;
            // TTS播放提示
            strncpy(s_voice.tts_text, "好的，再见", sizeof(s_voice.tts_text) - 1);
            s_voice.tts_pending = true;
        } else if (is_final && strlen(text) > 0) {
            // 最终结果，异步处理命令（不能在WebSocket回调中执行耗时操作）
            ESP_LOGI(TAG, "Command received, scheduling async processing");
            strncpy(s_voice.pending_command, text, sizeof(s_voice.pending_command) - 1);
            s_voice.command_pending = true;
        } else if (is_final && strlen(text) == 0) {
            // 空的final结果（用户没说话或识别失败），回到WAKEUP重新监听
            ESP_LOGI(TAG, "Empty final result in command state, restart listening");
            s_voice.asr_restart_requested = true;
            s_voice.pending_state = VOICE_STATE_WAKEUP;
        }
    }

    // 用户回调
    if (s_voice.result_cb) {
        bool is_wake = check_wake_word(text);
        s_voice.result_cb(text, is_wake, s_voice.result_user_data);
    }
}

// ASR错误回调
static void on_asr_error(int error_code, const char *error_msg, void *user_data)
{
    ESP_LOGE(TAG, "ASR error: code=%d, msg=%s", error_code, error_msg);

    // 显示错误
    char buf[64];
    snprintf(buf, sizeof(buf), "识别错误:%d", error_code);
    display_centered(buf);

    // 延迟后恢复
    vTaskDelay(pdMS_TO_TICKS(2000));

    // 根据状态恢复
    if (s_voice.state != VOICE_STATE_IDLE) {
        set_state(VOICE_STATE_WAKEUP);
    } else {
        set_state(VOICE_STATE_IDLE);
    }
}

// 处理识别出的命令
static void process_command(const char *text)
{
    ESP_LOGI(TAG, "Processing command: %s", text);

    set_state(VOICE_STATE_PROCESSING);

    // 停止ASR和录音
    audio_recorder_stop();
    xfyun_asr_stop();

    // 发送到AI对话服务
    chat_response_t response = {0};
    esp_err_t ret = chat_service_send(text, &response);

    if (ret == ESP_OK && response.success && strlen(response.full_response) > 0) {
        set_state(VOICE_STATE_RESPONDING);
        // 显示回复
        chat_service_display_on_oled(response.full_response);
        ESP_LOGI(TAG, "AI response: %s", response.full_response);
        // TTS播放AI回复
        xfyun_tts_speak(response.full_response);
    } else {
        display_centered("AI回复失败");
        ESP_LOGE(TAG, "Chat service error");
        // TTS播放错误提示
        xfyun_tts_speak("抱歉，我没有听清楚");
    }

    // TTS播放完成后继续监听
    set_state(VOICE_STATE_WAKEUP);
    s_voice.wakeup_time = xTaskGetTickCount();
}

// 音频数据回调
static void on_audio_data(const int16_t *data, size_t samples, void *user_data)
{
    // 处理超时情况（samples=0表示I2S读取超时）
    if (samples == 0 || data == NULL) {
        // 超时：如果之前在说话，增加静音计数
        if (s_voice.is_speaking) {
            s_voice.silence_count++;
            // 检测静音结束
            int silence_frames = s_voice.config.vad_silence_duration_ms / 100;  // 100ms每次超时
            if (s_voice.silence_count > silence_frames) {
                ESP_LOGI(TAG, "Silence detected (timeout), finishing ASR");
                s_voice.is_speaking = false;
                if (xfyun_asr_is_running()) {
                    xfyun_asr_finish();
                    // 只有LISTENING状态才切换到RECOGNIZING
                    // IDLE状态保持不变，等待ASR结果后检查唤醒词
                    if (s_voice.state == VOICE_STATE_LISTENING) {
                        set_state(VOICE_STATE_RECOGNIZING);
                    }
                }
            }
        }
        return;
    }

    // 计算音频能量
    int16_t energy = calculate_audio_energy(data, samples);

    // 调试：每50帧打印一次能量值（约2秒一次）
    static int debug_counter = 0;
    if (++debug_counter >= 50) {
        debug_counter = 0;
        ESP_LOGI(TAG, "[MIC DEBUG] energy=%d, threshold=%d, speaking=%d",
                 energy, s_voice.config.vad_threshold, s_voice.is_speaking);
    }

    // 启动后跳过前几帧，避免I2S启动噪音被误判为语音
    // 8帧 * 40ms = 320ms，足够跳过启动噪音脉冲
    #define STARTUP_SKIP_FRAMES 8
    if (s_voice.startup_skip_count < STARTUP_SKIP_FRAMES) {
        s_voice.startup_skip_count++;
        // 仍然发送音频到ASR，但跳过VAD判断
        if (xfyun_asr_is_running()) {
            xfyun_asr_send_audio(data, samples * sizeof(int16_t));
        }
        return;
    }

    // VAD判断
    bool is_speech = (energy > s_voice.config.vad_threshold);

    if (is_speech) {
        s_voice.speech_count++;
        s_voice.silence_count = 0;
        if (s_voice.speech_count > 2 && !s_voice.is_speaking) {
            s_voice.is_speaking = true;
            ESP_LOGI(TAG, "Speech started (energy=%d)", energy);
        }
    } else {
        s_voice.silence_count++;
        s_voice.speech_count = 0;
    }

    // 发送音频到ASR
    if (xfyun_asr_is_running()) {
        xfyun_asr_send_audio(data, samples * sizeof(int16_t));
    }

    // 检测静音结束（语音识别触发）- 针对有数据但能量低的情况
    int silence_frames = s_voice.config.vad_silence_duration_ms / 40;  // 40ms每帧
    if (s_voice.is_speaking && s_voice.silence_count > silence_frames) {
        ESP_LOGI(TAG, "Silence detected, finishing ASR");
        s_voice.is_speaking = false;

        if (xfyun_asr_is_running()) {
            xfyun_asr_finish();
            // 只有LISTENING状态才切换到RECOGNIZING
            // IDLE状态保持不变，等待ASR结果后检查唤醒词
            if (s_voice.state == VOICE_STATE_LISTENING) {
                set_state(VOICE_STATE_RECOGNIZING);
            }
        }
    }
}

// 主任务
static void voice_task(void *arg)
{
    ESP_LOGI(TAG, "Voice task started");

    while (!s_voice.stop_requested) {
        // 处理异步ASR停止请求（来自回调的请求）
        if (s_voice.asr_stop_requested) {
            s_voice.asr_stop_requested = false;
            ESP_LOGI(TAG, "Processing async ASR stop request");
            audio_recorder_stop();
            xfyun_asr_stop();
            set_state(s_voice.pending_state);
        }

        // 处理ASR重启请求（讯飞返回final结果后会话自动关闭，需要重启）
        if (s_voice.asr_restart_requested) {
            s_voice.asr_restart_requested = false;
            ESP_LOGI(TAG, "Processing ASR restart request");

            // 先停止当前会话（如果还在运行）
            audio_recorder_stop();
            xfyun_asr_stop();

            // 如果有待切换的状态，先切换状态
            if (s_voice.pending_state != s_voice.state &&
                s_voice.pending_state != VOICE_STATE_IDLE) {
                set_state(s_voice.pending_state);
            }

            // 短暂延时确保资源释放
            vTaskDelay(pdMS_TO_TICKS(50));

            // 重置VAD状态
            s_voice.silence_count = 0;
            s_voice.speech_count = 0;
            s_voice.is_speaking = false;
            s_voice.startup_skip_count = 0;  // 重置启动跳过计数

            // 重新启动ASR会话
            if (xfyun_asr_start() == ESP_OK) {
                audio_recorder_start(on_audio_data, NULL);
                ESP_LOGI(TAG, "ASR session restarted in %s state",
                         s_voice.state == VOICE_STATE_IDLE ? "IDLE" : "WAKEUP");
            } else {
                ESP_LOGE(TAG, "Failed to restart ASR session");
            }
        }

        // 处理异步TTS播放（在voice_task上下文中执行）
        if (s_voice.tts_pending) {
            s_voice.tts_pending = false;
            ESP_LOGI(TAG, "Playing TTS: %s", s_voice.tts_text);
            // TTS播放（阻塞直到完成）
            xfyun_tts_speak(s_voice.tts_text);
            s_voice.tts_text[0] = '\0';
            // 更新唤醒时间（TTS播放时间不计入超时）
            s_voice.wakeup_time = xTaskGetTickCount();
        }

        // 处理异步命令（在voice_task上下文中执行，避免栈溢出）
        if (s_voice.command_pending) {
            s_voice.command_pending = false;
            ESP_LOGI(TAG, "Processing async command: %s", s_voice.pending_command);
            process_command(s_voice.pending_command);
            s_voice.pending_command[0] = '\0';  // 清空缓冲区
        }

        switch (s_voice.state) {
            case VOICE_STATE_IDLE:
                // 空闲状态：启动ASR检测唤醒词
                if (!xfyun_asr_is_running()) {
                    s_voice.silence_count = 0;
                    s_voice.speech_count = 0;
                    s_voice.is_speaking = false;
                    s_voice.startup_skip_count = 0;  // 重置启动跳过计数

                    if (xfyun_asr_start() == ESP_OK) {
                        audio_recorder_start(on_audio_data, NULL);
                    } else {
                        ESP_LOGE(TAG, "Failed to start ASR in idle state");
                        vTaskDelay(pdMS_TO_TICKS(1000));
                    }
                }
                break;

            case VOICE_STATE_WAKEUP:
                // 唤醒状态：等待用户说话或超时
                if (!xfyun_asr_is_running()) {
                    s_voice.silence_count = 0;
                    s_voice.speech_count = 0;
                    s_voice.is_speaking = false;
                    s_voice.startup_skip_count = 0;  // 重置启动跳过计数

                    if (xfyun_asr_start() == ESP_OK) {
                        audio_recorder_start(on_audio_data, NULL);
                        set_state(VOICE_STATE_LISTENING);
                    }
                }

                // 检查超时
                if ((xTaskGetTickCount() - s_voice.wakeup_time) >
                    pdMS_TO_TICKS(s_voice.config.wake_timeout_ms)) {
                    ESP_LOGI(TAG, "Wakeup timeout, returning to idle");
                    audio_recorder_stop();
                    xfyun_asr_stop();
                    set_state(VOICE_STATE_IDLE);
                }
                break;

            case VOICE_STATE_LISTENING:
                // 监听状态：等待VAD触发或超时
                if ((xTaskGetTickCount() - s_voice.wakeup_time) >
                    pdMS_TO_TICKS(s_voice.config.wake_timeout_ms)) {
                    ESP_LOGI(TAG, "Listening timeout");
                    audio_recorder_stop();
                    xfyun_asr_stop();
                    set_state(VOICE_STATE_IDLE);
                }
                break;

            case VOICE_STATE_RECOGNIZING:
                // 等待识别结果（由回调处理）
                break;

            case VOICE_STATE_PROCESSING:
            case VOICE_STATE_RESPONDING:
                // 由process_command处理
                break;
        }

        vTaskDelay(pdMS_TO_TICKS(100));
    }

    // 清理
    audio_recorder_stop();
    xfyun_asr_stop();
    s_voice.is_running = false;

    ESP_LOGI(TAG, "Voice task stopped");
    vTaskDelete(NULL);
}

voice_recognition_config_t voice_recognition_get_default_config(void)
{
    voice_recognition_config_t config = {
        .xfyun_app_id = NULL,
        .xfyun_api_key = NULL,
        .xfyun_api_secret = NULL,
        .wake_word = DEFAULT_WAKE_WORD,
        .exit_word = DEFAULT_EXIT_WORD,
        .vad_threshold = DEFAULT_VAD_THRESHOLD,
        .vad_silence_duration_ms = DEFAULT_VAD_SILENCE_MS,
        .wake_timeout_ms = DEFAULT_WAKE_TIMEOUT_MS,
        .mic_bclk_pin = 4,
        .mic_ws_pin = 5,
        .mic_data_pin = 6,
    };
    return config;
}

esp_err_t voice_recognition_init(const voice_recognition_config_t *config)
{
    if (s_voice.is_initialized) {
        ESP_LOGW(TAG, "Already initialized");
        return ESP_OK;
    }

    if (!config || !config->xfyun_app_id || !config->xfyun_api_key || !config->xfyun_api_secret) {
        ESP_LOGE(TAG, "Invalid config: xfyun credentials required");
        return ESP_ERR_INVALID_ARG;
    }

    memset(&s_voice, 0, sizeof(s_voice));
    s_voice.config = *config;

    // 设置默认值
    if (!s_voice.config.wake_word) s_voice.config.wake_word = DEFAULT_WAKE_WORD;
    if (!s_voice.config.exit_word) s_voice.config.exit_word = DEFAULT_EXIT_WORD;
    if (s_voice.config.vad_threshold == 0) s_voice.config.vad_threshold = DEFAULT_VAD_THRESHOLD;
    if (s_voice.config.vad_silence_duration_ms == 0) s_voice.config.vad_silence_duration_ms = DEFAULT_VAD_SILENCE_MS;
    if (s_voice.config.wake_timeout_ms == 0) s_voice.config.wake_timeout_ms = DEFAULT_WAKE_TIMEOUT_MS;

    // 创建互斥锁
    s_voice.mutex = xSemaphoreCreateMutex();
    if (!s_voice.mutex) {
        return ESP_ERR_NO_MEM;
    }

    // 初始化音频录制
    audio_recorder_config_t audio_cfg = audio_recorder_get_default_config();
    audio_cfg.bclk_pin = s_voice.config.mic_bclk_pin;
    audio_cfg.ws_pin = s_voice.config.mic_ws_pin;
    audio_cfg.data_pin = s_voice.config.mic_data_pin;

    esp_err_t ret = audio_recorder_init(&audio_cfg);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to init audio recorder");
        vSemaphoreDelete(s_voice.mutex);
        return ret;
    }

    // 初始化讯飞ASR
    xfyun_asr_config_t asr_cfg = xfyun_asr_get_default_config();
    asr_cfg.app_id = s_voice.config.xfyun_app_id;
    asr_cfg.api_key = s_voice.config.xfyun_api_key;
    asr_cfg.api_secret = s_voice.config.xfyun_api_secret;

    ret = xfyun_asr_init(&asr_cfg);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to init xfyun ASR");
        audio_recorder_deinit();
        vSemaphoreDelete(s_voice.mutex);
        return ret;
    }

    // 设置ASR回调
    xfyun_asr_set_callbacks(on_asr_result, on_asr_error, NULL, NULL);

    s_voice.state = VOICE_STATE_IDLE;
    s_voice.is_initialized = true;

    ESP_LOGI(TAG, "Voice recognition initialized");
    ESP_LOGI(TAG, "  Wake word: %s", s_voice.config.wake_word);
    ESP_LOGI(TAG, "  Exit word: %s", s_voice.config.exit_word);
    return ESP_OK;
}

esp_err_t voice_recognition_start(void)
{
    if (!s_voice.is_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    if (s_voice.is_running) {
        return ESP_OK;
    }

    s_voice.stop_requested = false;
    s_voice.is_running = true;

    BaseType_t ret = xTaskCreate(voice_task, "voice_rec",
                                  VOICE_TASK_STACK_SIZE, NULL,
                                  VOICE_TASK_PRIORITY, &s_voice.task_handle);
    if (ret != pdPASS) {
        s_voice.is_running = false;
        return ESP_FAIL;
    }

    set_state(VOICE_STATE_IDLE);
    ESP_LOGI(TAG, "Voice recognition started");
    return ESP_OK;
}

void voice_recognition_stop(void)
{
    if (!s_voice.is_running) {
        return;
    }

    s_voice.stop_requested = true;

    while (s_voice.is_running) {
        vTaskDelay(pdMS_TO_TICKS(10));
    }

    s_voice.task_handle = NULL;
    ESP_LOGI(TAG, "Voice recognition stopped");
}

void voice_recognition_trigger_wakeup(void)
{
    if (s_voice.state == VOICE_STATE_IDLE) {
        audio_recorder_stop();
        xfyun_asr_stop();
        set_state(VOICE_STATE_WAKEUP);
        s_voice.wakeup_time = xTaskGetTickCount();
    }
}

void voice_recognition_exit_wakeup(void)
{
    if (s_voice.state != VOICE_STATE_IDLE) {
        audio_recorder_stop();
        xfyun_asr_stop();
        set_state(VOICE_STATE_IDLE);
    }
}

voice_state_t voice_recognition_get_state(void)
{
    return s_voice.state;
}

void voice_recognition_set_result_callback(voice_result_callback_t callback, void *user_data)
{
    s_voice.result_cb = callback;
    s_voice.result_user_data = user_data;
}

void voice_recognition_set_state_callback(voice_state_callback_t callback, void *user_data)
{
    s_voice.state_cb = callback;
    s_voice.state_user_data = user_data;
}

void voice_recognition_deinit(void)
{
    if (!s_voice.is_initialized) {
        return;
    }

    voice_recognition_stop();

    xfyun_asr_deinit();
    audio_recorder_deinit();

    if (s_voice.mutex) {
        vSemaphoreDelete(s_voice.mutex);
        s_voice.mutex = NULL;
    }

    s_voice.is_initialized = false;
    ESP_LOGI(TAG, "Voice recognition deinitialized");
}
