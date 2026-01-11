#ifndef DISPLAY_H
#define DISPLAY_H

// 屏幕布局常量
#define STATUS_BAR_HEIGHT  12   // 状态栏高度（像素）
#define CONTENT_START_Y    12   // 内容区起始Y坐标
#define SCREEN_WIDTH       128
#define SCREEN_HEIGHT      64

// 初始化OLED显示
void display_init(void);

// 清屏
void display_clear(void);

// 设置状态栏IP（右上角常驻显示）
void display_set_status_ip(const char *ip);

// 清除内容区（保留状态栏）
void display_clear_content(void);

// 重绘状态栏
void display_redraw_status(void);

// AP配网模式显示（热点名+密码）
void display_ap_mode(const char *ssid, const char *password, const char *ip);

// 显示一行文字（自动刷新）
void display_text(int x, int y, const char *text);

// 显示两行文字（自动刷新）
void display_two_lines(const char *line1, const char *line2);

// 居中显示一行文字
void display_centered(const char *text);

// 显示时间（格式化显示）
void display_time(const char *time_str);

// 显示天气（格式化显示）
void display_weather(const char *city, const char *weather, const char *temp);

// 显示时间和天气（合并显示）
void display_time_weather(const char *time_str, const char *weather, const char *temp);

// 完整天气信息显示
void display_full_weather(const char *date, const char *time,
                          const char *weather, const char *temp, const char *feels,
                          const char *humidity, const char *wind,
                          const char *cloud, const char *pressure);

// 获取OLED句柄（供弹球模块使用）
void* display_get_handle(void);

// 刷新显示
void display_refresh(void);

#endif
