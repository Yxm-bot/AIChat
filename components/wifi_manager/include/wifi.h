#ifndef WIFI_H
#define WIFI_H

#include <stdbool.h>

// WiFi模式
typedef enum {
    WIFI_MODE_NOT_CONNECTED,  // 未连接
    WIFI_MODE_AP_ACTIVE,      // AP热点模式（配网中）
    WIFI_MODE_STA_CONNECTED   // STA模式（已连接路由器）
} wifi_state_t;

// 初始化WiFi（自动判断模式）
void wifi_init(void);

// 获取当前WiFi状态
wifi_state_t wifi_get_state(void);

// 获取IP地址字符串
const char* wifi_get_ip(void);

// 获取AP模式的IP（固定192.168.4.1）
const char* wifi_get_ap_ip(void);

// 尝试连接指定WiFi（从网页配置调用）
bool wifi_connect(const char *ssid, const char *password);

// 检查是否有保存的WiFi配置
bool wifi_has_saved_config(void);

// 清除保存的WiFi配置（恢复出厂）
void wifi_clear_config(void);

// 延迟关闭AP热点（配网成功后调用）
void wifi_close_ap_later(void);

// 断开WiFi并启动AP模式（用于切换网络）
void wifi_disconnect_and_start_ap(void);

// 获取当前连接的WiFi名称
const char* wifi_get_ssid(void);

// 获取WiFi信号强度（RSSI）
int wifi_get_rssi(void);

// 只保存WiFi配置（不尝试连接，用于Save & Reboot场景）
bool wifi_save_config_only(const char *ssid, const char *password);

#endif
