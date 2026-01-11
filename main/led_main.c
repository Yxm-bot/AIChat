#include <stdio.h>
#include <string.h>
#include <time.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "wifi.h"
#include "display.h"
#include "time_service.h"
#include "web_server.h"
#include "chat_service.h"
#include "api_storage.h"
#include "voice_recognition.h"
#include "audio_player.h"
#include "xfyun_tts.h"

// ========== 讯飞语音识别配置 ==========
// 请在讯飞开放平台注册获取: https://www.xfyun.cn/
// TODO: 替换为你的讯飞API凭证
#define XFYUN_APP_ID        "06a36ca5"       // 讯飞APPID
#define XFYUN_API_KEY       "cf61a7fad3c820092990ec52516995ab"      // 讯飞APIKey
#define XFYUN_API_SECRET    "ZWVmNjdhYTY5N2ZmMTRjZmIxMDhhYzc3"   // 讯飞APISecret
// ======================================

static const char *TAG = "MAIN";

void app_main(void)
{
    ESP_LOGI(TAG, "=== ESP32-S3 启动 ===");

    // 1. 初始化显示模块
    display_init();
    display_clear();

    // 2. 初始化WiFi
    wifi_init();

    // 3. 启动Web服务器
    web_server_start();

    // 4. 根据WiFi状态显示不同界面
    if (wifi_get_state() == WIFI_MODE_AP_ACTIVE) {
        // AP配网模式 - 显示热点信息
        ESP_LOGI(TAG, "====================================");
        ESP_LOGI(TAG, "AP配网模式");
        ESP_LOGI(TAG, "热点名称: ESP32-Setup");
        ESP_LOGI(TAG, "热点密码: 12345678");
        ESP_LOGI(TAG, "配置地址: http://%s", wifi_get_ap_ip());
        ESP_LOGI(TAG, "====================================");

        display_ap_mode("ESP32-Setup", "12345678", wifi_get_ap_ip());

    } else {
        // STA模式 - 已连接WiFi
        time_service_init();

        // 初始化API存储
        api_storage_init();

        // 初始化AI聊天服务
        chat_config_t chat_cfg = chat_service_get_default_config();
        chat_cfg.max_history = 10;      // 保留10轮对话历史
        chat_cfg.auto_display = true;   // 自动在OLED上显示回复
        if (chat_service_init(&chat_cfg) == ESP_OK) {
            ESP_LOGI(TAG, "AI Chat service initialized");
        } else {
            ESP_LOGW(TAG, "AI Chat service init failed (API key may be missing)");
        }

        ESP_LOGI(TAG, "====================================");
        ESP_LOGI(TAG, "手机浏览器打开: http://%s", wifi_get_ip());
        ESP_LOGI(TAG, "AI Chat page: http://%s (Chat tab)", wifi_get_ip());
        ESP_LOGI(TAG, "====================================");

        // 设置状态栏IP（常驻显示）
        display_set_status_ip(wifi_get_ip());

        // 等待NTP时间同步（讯飞API签名需要准确时间）
        if (strcmp(XFYUN_APP_ID, "your_app_id") != 0) {
            ESP_LOGI(TAG, "Waiting for NTP time sync...");
            display_centered("时间同步中...");
            time_t now = 0;
            int retry = 0;
            while (now < 1700000000 && retry < 20) {  // 等待时间>2023年
                vTaskDelay(pdMS_TO_TICKS(500));
                time(&now);
                retry++;
            }
            if (now >= 1700000000) {
                ESP_LOGI(TAG, "NTP time synced: %ld", (long)now);
            } else {
                ESP_LOGW(TAG, "NTP sync timeout, voice recognition may fail");
            }
        }

        // 初始化语音识别和TTS（需要配置讯飞API凭证）
        if (strcmp(XFYUN_APP_ID, "your_app_id") != 0) {
            // 初始化TTS模块
            xfyun_tts_config_t tts_cfg = xfyun_tts_get_default_config();
            tts_cfg.app_id = XFYUN_APP_ID;
            tts_cfg.api_key = XFYUN_API_KEY;
            tts_cfg.api_secret = XFYUN_API_SECRET;
            tts_cfg.voice_name = "xiaoyan";
            tts_cfg.speed = 50;
            tts_cfg.volume = 80;

            if (xfyun_tts_init(&tts_cfg) == ESP_OK) {
                ESP_LOGI(TAG, "TTS service initialized");
            } else {
                ESP_LOGW(TAG, "TTS service init failed");
            }

            // 初始化语音识别模块
            voice_recognition_config_t voice_cfg = voice_recognition_get_default_config();
            voice_cfg.xfyun_app_id = XFYUN_APP_ID;
            voice_cfg.xfyun_api_key = XFYUN_API_KEY;
            voice_cfg.xfyun_api_secret = XFYUN_API_SECRET;
            voice_cfg.wake_word = "小爱同学";
            voice_cfg.exit_word = "关闭对话";

            // INMP441麦克风GPIO配置
            voice_cfg.mic_bclk_pin = 1;    // SCK -> GPIO 1
            voice_cfg.mic_ws_pin = 2;      // WS  -> GPIO 2
            voice_cfg.mic_data_pin = 3;    // SD  -> GPIO 3

            if (voice_recognition_init(&voice_cfg) == ESP_OK) {
                voice_recognition_start();
                ESP_LOGI(TAG, "Voice recognition started (wake word: 小爱同学)");
            } else {
                ESP_LOGW(TAG, "Voice recognition init failed");
            }
        } else {
            ESP_LOGW(TAG, "Voice recognition disabled: please configure XFYUN_APP_ID/KEY/SECRET in led_main.c");
            display_clear();
            display_redraw_status();
            display_centered("Hello");
        }
    }

    ESP_LOGI(TAG, "系统就绪！");

    // 主循环
    while (1) {
        vTaskDelay(1000 / portTICK_PERIOD_MS);
    }
}
