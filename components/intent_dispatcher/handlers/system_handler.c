/**
 * @file system_handler.c
 * @brief 系统信息意图处理器
 *
 * 提供WiFi状态、IP地址、系统状态等查询
 */

#include "intent_handlers.h"
#include "wifi.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_heap_caps.h"
#include <string.h>

static const char *TAG = "SYSTEM_HANDLER";

/**
 * @brief 系统信息意图处理器
 */
esp_err_t system_intent_handler(const intent_result_t *result, intent_response_t *response)
{
    if (!result || !response) {
        return ESP_ERR_INVALID_ARG;
    }

    response->handled = true;
    response->success = true;

    if (strcmp(result->action, "wifi") == 0) {
        // WiFi状态查询
        wifi_state_t state = wifi_get_state();

        if (state == WIFI_MODE_STA_CONNECTED) {
            const char *ssid = wifi_get_ssid();
            int rssi = wifi_get_rssi();
            const char *signal = "良好";
            if (rssi < -70) signal = "较弱";
            else if (rssi < -50) signal = "良好";
            else signal = "很强";

            snprintf(response->tts_text, sizeof(response->tts_text),
                     "已连接WiFi %s，信号%s", ssid, signal);
            snprintf(response->display_text, sizeof(response->display_text),
                     "WiFi: %s", ssid);
            ESP_LOGI(TAG, "WiFi connected: %s, RSSI: %d", ssid, rssi);

        } else if (state == WIFI_MODE_AP_ACTIVE) {
            snprintf(response->tts_text, sizeof(response->tts_text),
                     "当前处于配网模式，请连接热点进行配置");
            snprintf(response->display_text, sizeof(response->display_text),
                     "AP Mode");
            ESP_LOGI(TAG, "WiFi in AP mode");

        } else {
            snprintf(response->tts_text, sizeof(response->tts_text),
                     "WiFi未连接");
            snprintf(response->display_text, sizeof(response->display_text),
                     "WiFi: 未连接");
            ESP_LOGI(TAG, "WiFi not connected");
        }

    } else if (strcmp(result->action, "ip") == 0) {
        // IP地址查询
        wifi_state_t state = wifi_get_state();
        const char *ip = NULL;

        if (state == WIFI_MODE_STA_CONNECTED) {
            ip = wifi_get_ip();
        } else if (state == WIFI_MODE_AP_ACTIVE) {
            ip = wifi_get_ap_ip();
        }

        if (ip && strlen(ip) > 0) {
            snprintf(response->tts_text, sizeof(response->tts_text),
                     "设备IP地址是%s", ip);
            snprintf(response->display_text, sizeof(response->display_text),
                     "IP: %s", ip);
            ESP_LOGI(TAG, "IP: %s", ip);
        } else {
            snprintf(response->tts_text, sizeof(response->tts_text),
                     "当前没有IP地址");
            snprintf(response->display_text, sizeof(response->display_text),
                     "IP: N/A");
        }

    } else if (strcmp(result->action, "status") == 0) {
        // 系统状态查询
        size_t free_heap = esp_get_free_heap_size();
        size_t min_heap = esp_get_minimum_free_heap_size();

        snprintf(response->tts_text, sizeof(response->tts_text),
                 "系统运行正常，可用内存%d千字节", (int)(free_heap / 1024));
        snprintf(response->display_text, sizeof(response->display_text),
                 "Free: %dKB", (int)(free_heap / 1024));
        ESP_LOGI(TAG, "System status: free=%d, min=%d", (int)free_heap, (int)min_heap);

    } else {
        // 默认返回综合状态
        wifi_state_t state = wifi_get_state();
        size_t free_heap = esp_get_free_heap_size();
        const char *wifi_status = (state == WIFI_MODE_STA_CONNECTED) ? "已连接" : "未连接";

        snprintf(response->tts_text, sizeof(response->tts_text),
                 "系统运行正常，WiFi%s，内存剩余%d千字节",
                 wifi_status, (int)(free_heap / 1024));
        snprintf(response->display_text, sizeof(response->display_text),
                 "OK %dKB", (int)(free_heap / 1024));
    }

    return ESP_OK;
}
