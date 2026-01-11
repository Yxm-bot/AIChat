#include "wifi.h"
#include "display.h"
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "freertos/timers.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "nvs.h"

#define AP_SSID       "ESP32-Setup"
#define AP_PASSWORD   "12345678"
#define AP_MAX_CONN   4

#define NVS_NAMESPACE "wifi_cfg"
#define NVS_KEY_SSID  "ssid"
#define NVS_KEY_PASS  "password"

static const char *TAG = "WIFI";
static char sta_ip_str[16] = "0.0.0.0";
static char ap_ip_str[16] = "192.168.4.1";
static char current_ssid[33] = "";
static wifi_state_t current_state = WIFI_MODE_NOT_CONNECTED;
static EventGroupHandle_t wifi_event_group;
static esp_netif_t *sta_netif = NULL;
static esp_netif_t *ap_netif = NULL;
static bool manual_connect = false;  // 手动连接标志
static bool switching_to_ap = false; // 正在切换到AP模式标志

#define WIFI_CONNECTED_BIT BIT0
#define WIFI_FAIL_BIT      BIT1

// 从NVS读取保存的WiFi配置
static bool load_wifi_config(char *ssid, size_t ssid_len, char *pass, size_t pass_len)
{
    nvs_handle_t handle;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READONLY, &handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "NVS打开失败: %d", err);
        return false;
    }

    err = nvs_get_str(handle, NVS_KEY_SSID, ssid, &ssid_len);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "读取SSID失败: %d", err);
        nvs_close(handle);
        return false;
    }

    err = nvs_get_str(handle, NVS_KEY_PASS, pass, &pass_len);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "读取密码失败: %d", err);
        nvs_close(handle);
        return false;
    }

    nvs_close(handle);
    ESP_LOGI(TAG, "读取已保存的WiFi: SSID=[%s] 密码长度=%d 密码=[%s]", ssid, strlen(pass), pass);
    return true;
}

// 保存WiFi配置到NVS
static bool save_wifi_config(const char *ssid, const char *pass)
{
    nvs_handle_t handle;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "NVS打开失败: %d", err);
        return false;
    }

    err = nvs_set_str(handle, NVS_KEY_SSID, ssid);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "保存SSID失败: %d", err);
        nvs_close(handle);
        return false;
    }

    err = nvs_set_str(handle, NVS_KEY_PASS, pass);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "保存密码失败: %d", err);
        nvs_close(handle);
        return false;
    }

    err = nvs_commit(handle);
    nvs_close(handle);

    ESP_LOGI(TAG, "WiFi配置已保存: SSID=[%s] 密码长度=%d 密码=[%s]", ssid, strlen(pass), pass);
    return true;
}

// WiFi事件处理
static void wifi_event_handler(void *arg, esp_event_base_t event_base,
                               int32_t event_id, void *event_data)
{
    if (event_base == WIFI_EVENT) {
        switch (event_id) {
            case WIFI_EVENT_STA_START:
                ESP_LOGI(TAG, "STA启动");
                // 如果正在切换到AP模式，不要自动连接
                if (!manual_connect && !switching_to_ap) {
                    ESP_LOGI(TAG, "自动连接...");
                    esp_wifi_connect();
                }
                break;
            case WIFI_EVENT_STA_DISCONNECTED: {
                wifi_event_sta_disconnected_t *event = (wifi_event_sta_disconnected_t *)event_data;
                ESP_LOGW(TAG, "WiFi断开, 原因码=%d", event->reason);
                // 常见原因: 1=AP关闭, 2=认证失败, 15=握手超时, 201=找不到AP
                if (event->reason == WIFI_REASON_NO_AP_FOUND) {
                    ESP_LOGW(TAG, "原因: 找不到AP (热点未开启或名称错误)");
                } else if (event->reason == WIFI_REASON_AUTH_FAIL) {
                    ESP_LOGW(TAG, "原因: 认证失败 (密码错误)");
                } else if (event->reason == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT) {
                    ESP_LOGW(TAG, "原因: 握手超时 (密码错误或信号弱)");
                } else if (event->reason == WIFI_REASON_BEACON_TIMEOUT ||
                           event->reason == WIFI_REASON_ASSOC_LEAVE ||
                           event->reason == 1) {
                    ESP_LOGW(TAG, "原因: AP已关闭或信号丢失");
                }

                // 如果正在切换到AP模式，不处理
                if (switching_to_ap) {
                    break;
                }

                // 如果之前是已连接状态（运行中断开），切换到AP模式
                if (current_state == WIFI_MODE_STA_CONNECTED) {
                    ESP_LOGI(TAG, "运行中WiFi断开，切换到AP配网模式...");
                    current_state = WIFI_MODE_NOT_CONNECTED;

                    // 停止STA，启动AP
                    esp_wifi_stop();

                    wifi_config_t ap_config = {
                        .ap = {
                            .ssid = AP_SSID,
                            .ssid_len = strlen(AP_SSID),
                            .password = AP_PASSWORD,
                            .max_connection = AP_MAX_CONN,
                            .authmode = WIFI_AUTH_WPA2_PSK,
                        },
                    };
                    esp_wifi_set_mode(WIFI_MODE_AP);
                    esp_wifi_set_config(WIFI_IF_AP, &ap_config);
                    esp_wifi_start();

                    // 更新OLED显示
                    display_ap_mode("ESP32-Setup", "12345678", "192.168.4.1");
                } else {
                    // 初始连接阶段的失败，只设置事件位
                    current_state = WIFI_MODE_NOT_CONNECTED;
                    xEventGroupSetBits(wifi_event_group, WIFI_FAIL_BIT);
                }
                break;
            }
            case WIFI_EVENT_AP_START:
                ESP_LOGI(TAG, "AP热点已启动");
                ESP_LOGI(TAG, "热点名称: %s", AP_SSID);
                ESP_LOGI(TAG, "热点密码: %s", AP_PASSWORD);
                ESP_LOGI(TAG, "配置地址: http://%s", ap_ip_str);
                current_state = WIFI_MODE_AP_ACTIVE;
                break;
            case WIFI_EVENT_AP_STACONNECTED:
                ESP_LOGI(TAG, "Device connected to AP");
                break;
            case WIFI_EVENT_AP_STADISCONNECTED:
                ESP_LOGI(TAG, "Device disconnected from AP");
                break;
        }
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *event = (ip_event_got_ip_t *)event_data;
        sprintf(sta_ip_str, IPSTR, IP2STR(&event->ip_info.ip));
        ESP_LOGI(TAG, "WiFi连接成功!");
        ESP_LOGI(TAG, "IP地址: %s", sta_ip_str);
        current_state = WIFI_MODE_STA_CONNECTED;
        xEventGroupSetBits(wifi_event_group, WIFI_CONNECTED_BIT);
    }
}

// 启动AP热点模式
static void start_ap_mode(void)
{
    ESP_LOGI(TAG, "启动AP配网模式...");

    wifi_config_t ap_config = {
        .ap = {
            .ssid = AP_SSID,
            .ssid_len = strlen(AP_SSID),
            .password = AP_PASSWORD,
            .max_connection = AP_MAX_CONN,
            .authmode = WIFI_AUTH_WPA2_PSK,
        },
    };

    esp_wifi_set_mode(WIFI_MODE_AP);
    esp_wifi_set_config(WIFI_IF_AP, &ap_config);
    esp_wifi_start();
}

// 尝试连接STA模式（带重试机制）
#define WIFI_CONNECT_RETRY_COUNT  5   // 重试次数
#define WIFI_CONNECT_RETRY_DELAY  10  // 每次等待秒数

static bool try_connect_sta(const char *ssid, const char *password)
{
    ESP_LOGI(TAG, "尝试连接WiFi: %s", ssid);

    wifi_config_t sta_config = {0};
    strncpy((char *)sta_config.sta.ssid, ssid, sizeof(sta_config.sta.ssid) - 1);
    strncpy((char *)sta_config.sta.password, password, sizeof(sta_config.sta.password) - 1);

    esp_wifi_set_mode(WIFI_MODE_STA);
    esp_wifi_set_config(WIFI_IF_STA, &sta_config);
    esp_wifi_start();

    // 多次重试连接
    for (int retry = 0; retry < WIFI_CONNECT_RETRY_COUNT; retry++) {
        ESP_LOGI(TAG, "连接尝试 %d/%d，等待%d秒...", retry + 1, WIFI_CONNECT_RETRY_COUNT, WIFI_CONNECT_RETRY_DELAY);

        // 清除之前的事件位
        xEventGroupClearBits(wifi_event_group, WIFI_CONNECTED_BIT | WIFI_FAIL_BIT);

        // 触发连接
        if (retry > 0) {
            esp_wifi_connect();
        }

        // 等待连接结果
        EventBits_t bits = xEventGroupWaitBits(wifi_event_group,
                                               WIFI_CONNECTED_BIT | WIFI_FAIL_BIT,
                                               pdTRUE, pdFALSE,
                                               (WIFI_CONNECT_RETRY_DELAY * 1000) / portTICK_PERIOD_MS);

        if (bits & WIFI_CONNECTED_BIT) {
            strncpy(current_ssid, ssid, sizeof(current_ssid) - 1);
            ESP_LOGI(TAG, "连接成功!");
            return true;
        }

        if (retry < WIFI_CONNECT_RETRY_COUNT - 1) {
            ESP_LOGW(TAG, "连接失败，%d秒后重试...", 3);
            vTaskDelay(pdMS_TO_TICKS(3000));
        }
    }

    ESP_LOGE(TAG, "所有重试均失败");
    return false;
}

void wifi_init(void)
{
    // 初始化NVS
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }

    // 创建事件组
    wifi_event_group = xEventGroupCreate();

    // 初始化网络接口
    esp_netif_init();
    esp_event_loop_create_default();
    sta_netif = esp_netif_create_default_wifi_sta();
    ap_netif = esp_netif_create_default_wifi_ap();

    // WiFi初始化
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    esp_wifi_init(&cfg);

    // 注册事件处理
    esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL);
    esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler, NULL);

    // 检查是否有保存的WiFi配置
    char saved_ssid[33] = {0};
    char saved_pass[65] = {0};
    size_t ssid_len = sizeof(saved_ssid);
    size_t pass_len = sizeof(saved_pass);

    if (load_wifi_config(saved_ssid, ssid_len, saved_pass, pass_len)) {
        // 有保存的配置，尝试连接
        if (try_connect_sta(saved_ssid, saved_pass)) {
            ESP_LOGI(TAG, "使用保存的配置连接成功!");
            return;
        }
        ESP_LOGW(TAG, "保存的配置连接失败，启动AP模式");
        esp_wifi_stop();
    } else {
        ESP_LOGI(TAG, "没有保存的WiFi配置");
    }

    // 启动AP配网模式
    start_ap_mode();
}

wifi_state_t wifi_get_state(void)
{
    return current_state;
}

const char* wifi_get_ip(void)
{
    return sta_ip_str;
}

const char* wifi_get_ap_ip(void)
{
    return ap_ip_str;
}

bool wifi_connect(const char *ssid, const char *password)
{
    if (!ssid || strlen(ssid) == 0) {
        return false;
    }

    ESP_LOGI(TAG, "收到配网请求: %s", ssid);

    // 使用APSTA模式（保持AP热点的同时连接新WiFi）
    wifi_config_t sta_config = {0};
    strncpy((char *)sta_config.sta.ssid, ssid, sizeof(sta_config.sta.ssid) - 1);
    strncpy((char *)sta_config.sta.password, password, sizeof(sta_config.sta.password) - 1);

    // 切换到APSTA模式
    esp_wifi_set_mode(WIFI_MODE_APSTA);
    esp_wifi_set_config(WIFI_IF_STA, &sta_config);
    esp_wifi_connect();

    // 等待连接结果（最多15秒）
    EventBits_t bits = xEventGroupWaitBits(wifi_event_group,
                                           WIFI_CONNECTED_BIT | WIFI_FAIL_BIT,
                                           pdTRUE, pdFALSE,
                                           15000 / portTICK_PERIOD_MS);

    if (bits & WIFI_CONNECTED_BIT) {
        // 连接成功，保存配置和SSID
        save_wifi_config(ssid, password);
        strncpy(current_ssid, ssid, sizeof(current_ssid) - 1);
        current_state = WIFI_MODE_STA_CONNECTED;
        ESP_LOGI(TAG, "配网成功，IP: %s", sta_ip_str);
        // AP热点稍后关闭（让HTTP响应先发送完成）
        return true;
    }

    // 连接失败，保持AP模式
    ESP_LOGE(TAG, "连接失败，保持AP模式");
    esp_wifi_set_mode(WIFI_MODE_AP);
    current_state = WIFI_MODE_AP_ACTIVE;
    return false;
}

bool wifi_has_saved_config(void)
{
    nvs_handle_t handle;
    if (nvs_open(NVS_NAMESPACE, NVS_READONLY, &handle) != ESP_OK) {
        return false;
    }

    size_t len = 0;
    esp_err_t err = nvs_get_str(handle, NVS_KEY_SSID, NULL, &len);
    nvs_close(handle);

    return (err == ESP_OK && len > 0);
}

void wifi_clear_config(void)
{
    nvs_handle_t handle;
    if (nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle) == ESP_OK) {
        nvs_erase_all(handle);
        nvs_commit(handle);
        nvs_close(handle);
        ESP_LOGI(TAG, "WiFi配置已清除");
    }
}

// 定时器回调：关闭AP热点
static void close_ap_timer_callback(TimerHandle_t timer)
{
    esp_wifi_set_mode(WIFI_MODE_STA);
    ESP_LOGI(TAG, "AP热点已关闭");
    xTimerDelete(timer, 0);  // 删除一次性定时器
}

// 延迟关闭AP热点（使用定时器）
void wifi_close_ap_later(void)
{
    TimerHandle_t timer = xTimerCreate(
        "close_ap",                      // 定时器名称
        pdMS_TO_TICKS(3000),             // 3秒后触发
        pdFALSE,                         // 不重复（一次性）
        NULL,                            // 无参数
        close_ap_timer_callback          // 回调函数
    );
    if (timer) {
        xTimerStart(timer, 0);
    }
}

// 断开WiFi并启动AP模式
void wifi_disconnect_and_start_ap(void)
{
    ESP_LOGI(TAG, "断开WiFi，启动AP模式...");

    // 设置标志，阻止自动重连
    switching_to_ap = true;

    // 清除保存的配置
    wifi_clear_config();

    // 清除当前状态
    current_ssid[0] = '\0';
    strcpy(sta_ip_str, "0.0.0.0");

    // 停止当前WiFi
    esp_wifi_disconnect();
    esp_wifi_stop();

    // 清除STA配置（防止残留）
    wifi_config_t sta_config = {0};
    esp_wifi_set_config(WIFI_IF_STA, &sta_config);

    // 启动纯AP模式
    wifi_config_t ap_config = {
        .ap = {
            .ssid = AP_SSID,
            .ssid_len = strlen(AP_SSID),
            .password = AP_PASSWORD,
            .max_connection = AP_MAX_CONN,
            .authmode = WIFI_AUTH_WPA2_PSK,
        },
    };

    esp_wifi_set_mode(WIFI_MODE_AP);
    esp_wifi_set_config(WIFI_IF_AP, &ap_config);
    esp_wifi_start();

    current_state = WIFI_MODE_AP_ACTIVE;
    switching_to_ap = false;  // 切换完成
    ESP_LOGI(TAG, "AP模式已启动: %s", AP_SSID);
}

// 获取当前连接的WiFi名称
const char* wifi_get_ssid(void)
{
    return current_ssid;
}

// 获取WiFi信号强度
int wifi_get_rssi(void)
{
    wifi_ap_record_t ap_info;
    if (esp_wifi_sta_get_ap_info(&ap_info) == ESP_OK) {
        return ap_info.rssi;
    }
    return 0;
}

// 只保存WiFi配置（不尝试连接，用于Save & Reboot场景）
bool wifi_save_config_only(const char *ssid, const char *password)
{
    if (!ssid || strlen(ssid) == 0) {
        ESP_LOGE(TAG, "SSID不能为空");
        return false;
    }

    ESP_LOGI(TAG, "=== Save & Reboot ===");
    ESP_LOGI(TAG, "收到配置: SSID=[%s] 密码长度=%d 密码=[%s]", ssid, strlen(password ? password : ""), password ? password : "(null)");

    bool result = save_wifi_config(ssid, password ? password : "");

    if (result) {
        ESP_LOGI(TAG, "配置保存成功，准备重启...");
    } else {
        ESP_LOGE(TAG, "配置保存失败!");
    }

    return result;
}
