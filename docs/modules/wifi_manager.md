# wifi_manager 模块

## 功能
WiFi连接管理，支持AP配网模式和STA模式自动切换。

## 工作模式

| 模式 | 枚举值 | 说明 |
|------|--------|------|
| WIFI_MODE_NOT_CONNECTED | 0 | 未连接 |
| WIFI_MODE_AP_ACTIVE | 1 | AP热点模式（配网中） |
| WIFI_MODE_STA_CONNECTED | 2 | STA模式（已连接路由器） |

## 接口

| 函数 | 说明 |
|------|------|
| `wifi_init()` | 初始化WiFi（自动判断模式） |
| `wifi_get_state()` | 获取当前状态 |
| `wifi_get_ip()` | 获取STA模式IP地址 |
| `wifi_get_ap_ip()` | 获取AP模式IP（固定192.168.4.1） |
| `wifi_connect(ssid, password)` | 连接指定WiFi |
| `wifi_has_saved_config()` | 检查是否有保存的配置 |
| `wifi_clear_config()` | 清除保存的配置 |
| `wifi_close_ap_later()` | 延迟关闭AP热点 |
| `wifi_disconnect_and_start_ap()` | 断开并启动AP模式 |
| `wifi_get_ssid()` | 获取当前WiFi名称 |
| `wifi_get_rssi()` | 获取信号强度 |
| `wifi_save_config_only(ssid, password)` | 仅保存配置不连接 |

## 配网流程

```
启动 → 检查NVS是否有配置
       ├─ 有 → STA模式连接
       │       ├─ 成功 → WIFI_MODE_STA_CONNECTED
       │       └─ 失败 → AP模式
       └─ 无 → AP模式

AP模式：
  热点名称: ESP32-Setup
  热点密码: 12345678
  配置地址: http://192.168.4.1
```

## 使用示例

```c
wifi_init();

if (wifi_get_state() == WIFI_MODE_AP_ACTIVE) {
    // 显示配网信息
    printf("AP: ESP32-Setup, IP: %s\n", wifi_get_ap_ip());
} else {
    // 已连接
    printf("Connected to %s, IP: %s\n", wifi_get_ssid(), wifi_get_ip());
}
```

## 依赖
- esp_wifi
- nvs_flash
