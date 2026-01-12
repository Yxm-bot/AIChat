# display 模块

## 功能
SSD1306 OLED显示驱动，128x64像素，支持中英文混合显示。

## 屏幕布局

```
┌────────────────────────────┐ Y=0
│       状态栏 (12px)        │
├────────────────────────────┤ Y=12
│                            │
│       内容区 (52px)        │
│                            │
└────────────────────────────┘ Y=64
```

| 常量 | 值 | 说明 |
|------|-----|------|
| SCREEN_WIDTH | 128 | 屏幕宽度 |
| SCREEN_HEIGHT | 64 | 屏幕高度 |
| STATUS_BAR_HEIGHT | 12 | 状态栏高度 |
| CONTENT_START_Y | 12 | 内容区起始Y |

## 接口

| 函数 | 说明 |
|------|------|
| `display_init()` | 初始化OLED |
| `display_clear()` | 清屏 |
| `display_set_status_ip(ip)` | 设置状态栏IP |
| `display_clear_content()` | 清除内容区（保留状态栏） |
| `display_redraw_status()` | 重绘状态栏 |
| `display_ap_mode(ssid, password, ip)` | 显示AP配网信息 |
| `display_text(x, y, text)` | 显示文字 |
| `display_two_lines(line1, line2)` | 显示两行文字 |
| `display_centered(text)` | 居中显示 |
| `display_time(time_str)` | 显示时间 |
| `display_weather(city, weather, temp)` | 显示天气 |
| `display_time_weather(time, weather, temp)` | 显示时间和天气 |
| `display_full_weather(...)` | 显示完整天气信息 |
| `display_get_handle()` | 获取OLED句柄 |
| `display_refresh()` | 刷新显示 |

## 使用示例

```c
display_init();
display_clear();
display_set_status_ip("192.168.1.100");
display_centered("Hello World");
display_two_lines("Line 1", "Line 2");
```

## 依赖
- ssd1306（espressif组件）
- font_render
