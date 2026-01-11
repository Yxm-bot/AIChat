#include "display.h"
#include "ssd1306.h"
#include "font_render.h"
#include "driver/i2c.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include <string.h>

#define I2C_SDA_PIN   8
#define I2C_SCL_PIN   9

static const char *TAG = "DISPLAY";
static ssd1306_handle_t oled_handle = NULL;
static char status_ip[20] = "";  // 状态栏IP

void display_init(void)
{
    i2c_config_t i2c_cfg = {
        .mode = I2C_MODE_MASTER,
        .sda_io_num = I2C_SDA_PIN,
        .scl_io_num = I2C_SCL_PIN,
        .sda_pullup_en = GPIO_PULLUP_ENABLE,
        .scl_pullup_en = GPIO_PULLUP_ENABLE,
        .master.clk_speed = 400000,
    };

    i2c_param_config(I2C_NUM_0, &i2c_cfg);
    i2c_driver_install(I2C_NUM_0, I2C_MODE_MASTER, 0, 0, 0);

    oled_handle = ssd1306_create(I2C_NUM_0, SSD1306_I2C_ADDRESS);
    ESP_LOGI(TAG, "OLED显示模块初始化完成");
}

void display_clear(void)
{
    if (oled_handle) {
        ssd1306_clear_screen(oled_handle, 0x00);
    }
}

// 设置状态栏IP
void display_set_status_ip(const char *ip)
{
    if (ip) {
        strncpy(status_ip, ip, sizeof(status_ip) - 1);
        status_ip[sizeof(status_ip) - 1] = '\0';
    } else {
        status_ip[0] = '\0';
    }
}

// 重绘状态栏（右上角显示IP）
void display_redraw_status(void)
{
    if (oled_handle && status_ip[0]) {
        // 清除状态栏区域
        for (int y = 0; y < STATUS_BAR_HEIGHT; y++) {
            for (int x = 0; x < SCREEN_WIDTH; x++) {
                ssd1306_fill_point(oled_handle, x, y, 0);
            }
        }
        // 右上角显示IP（小字体）
        int ip_len = strlen(status_ip);
        int ip_x = SCREEN_WIDTH - (ip_len * 6);  // 6像素/字符
        if (ip_x < 0) ip_x = 0;
        ssd1306_draw_string(oled_handle, ip_x, 0, (const uint8_t *)status_ip, 12, 1);
    }
}

// 清除内容区（保留状态栏）
void display_clear_content(void)
{
    if (oled_handle) {
        for (int y = CONTENT_START_Y; y < SCREEN_HEIGHT; y++) {
            for (int x = 0; x < SCREEN_WIDTH; x++) {
                ssd1306_fill_point(oled_handle, x, y, 0);
            }
        }
    }
}

// AP配网模式显示
void display_ap_mode(const char *ssid, const char *password, const char *ip)
{
    if (oled_handle) {
        ssd1306_clear_screen(oled_handle, 0x00);
        // 标题
        ssd1306_draw_string(oled_handle, 20, 0, (const uint8_t *)"WiFi Setup", 12, 1);
        // 热点名
        ssd1306_draw_string(oled_handle, 0, 16, (const uint8_t *)"SSID:", 12, 1);
        if (ssid) {
            ssd1306_draw_string(oled_handle, 36, 16, (const uint8_t *)ssid, 12, 1);
        }
        // 密码
        ssd1306_draw_string(oled_handle, 0, 30, (const uint8_t *)"Pass:", 12, 1);
        if (password) {
            ssd1306_draw_string(oled_handle, 36, 30, (const uint8_t *)password, 12, 1);
        }
        // IP地址
        ssd1306_draw_string(oled_handle, 0, 46, (const uint8_t *)"Open:", 12, 1);
        if (ip) {
            ssd1306_draw_string(oled_handle, 36, 46, (const uint8_t *)ip, 12, 1);
        }
        ssd1306_refresh_gram(oled_handle);
    }
}

void display_text(int x, int y, const char *text)
{
    if (oled_handle && text) {
        // Use UTF-8 font renderer for Chinese support (12x12 for smaller display)
        // mode=0: normal display (black background, white text)
        font_draw_string_utf8(oled_handle, x, y, text, FONT_SIZE_12, 0);
        ssd1306_refresh_gram(oled_handle);
    }
}

void display_two_lines(const char *line1, const char *line2)
{
    if (oled_handle) {
        display_clear_content();  // 只清除内容区
        if (line1) {
            // Use UTF-8 font renderer for Chinese support (12x12)
            // mode=0: normal display (black background, white text)
            font_draw_string_utf8(oled_handle, 0, CONTENT_START_Y + 2, line1, FONT_SIZE_12, 0);
        }
        if (line2) {
            font_draw_string_utf8(oled_handle, 0, CONTENT_START_Y + 16, line2, FONT_SIZE_12, 0);
        }
        display_redraw_status();  // 重绘状态栏
        ssd1306_refresh_gram(oled_handle);
    }
}

// 居中显示一行文字
void display_centered(const char *text)
{
    if (oled_handle && text) {
        display_clear_content();
        int len = strlen(text);
        int x = (SCREEN_WIDTH - len * 6) / 2;  // 12号字体每字符6像素宽
        if (x < 0) x = 0;
        int y = CONTENT_START_Y + (SCREEN_HEIGHT - CONTENT_START_Y - 12) / 2;  // 垂直居中
        // Use UTF-8 font renderer for Chinese support (12x12)
        // mode=0: normal display (black background, white text)
        font_draw_string_utf8(oled_handle, x, y, text, FONT_SIZE_12, 0);
        display_redraw_status();
        ssd1306_refresh_gram(oled_handle);
    }
}

void display_time(const char *time_str)
{
    if (oled_handle && time_str) {
        ssd1306_clear_screen(oled_handle, 0x00);
        // 标题
        ssd1306_draw_string(oled_handle, 30, 8, (const uint8_t *)"Time", 16, 1);
        // 时间
        ssd1306_draw_string(oled_handle, 10, 35, (const uint8_t *)time_str, 16, 1);
        ssd1306_refresh_gram(oled_handle);
    }
}

void display_weather(const char *city, const char *weather, const char *temp)
{
    if (oled_handle) {
        ssd1306_clear_screen(oled_handle, 0x00);
        // 城市
        if (city) {
            ssd1306_draw_string(oled_handle, 0, 5, (const uint8_t *)city, 16, 1);
        }
        // 天气
        if (weather) {
            ssd1306_draw_string(oled_handle, 0, 25, (const uint8_t *)weather, 16, 1);
        }
        // 温度
        if (temp) {
            ssd1306_draw_string(oled_handle, 0, 45, (const uint8_t *)temp, 16, 1);
        }
        ssd1306_refresh_gram(oled_handle);
    }
}

void display_time_weather(const char *time_str, const char *weather, const char *temp)
{
    if (oled_handle) {
        ssd1306_clear_screen(oled_handle, 0x00);
        if (time_str) {
            ssd1306_draw_string(oled_handle, 0, 5, (const uint8_t *)time_str, 16, 1);
        }
        if (weather) {
            ssd1306_draw_string(oled_handle, 0, 28, (const uint8_t *)weather, 16, 1);
        }
        if (temp) {
            ssd1306_draw_string(oled_handle, 0, 48, (const uint8_t *)temp, 16, 1);
        }
        ssd1306_refresh_gram(oled_handle);
    }
}

void display_full_weather(const char *date, const char *time,
                          const char *weather, const char *temp, const char *feels,
                          const char *humidity, const char *wind,
                          const char *cloud, const char *pressure)
{
    if (oled_handle) {
        display_clear_content();  // 只清除内容区
        char buf[24];

        // 第1行: "01-02 13:09  Sunny" (日期时间+天气)
        if (date && time && weather) {
            const char *d = (strlen(date) > 5) ? date + 5 : date;
            char short_time[6];
            strncpy(short_time, time, 5);
            short_time[5] = '\0';
            snprintf(buf, sizeof(buf), "%s %s", d, short_time);
            ssd1306_draw_string(oled_handle, 0, CONTENT_START_Y, (const uint8_t *)buf, 12, 1);
            ssd1306_draw_string(oled_handle, 80, CONTENT_START_Y, (const uint8_t *)weather, 12, 1);
        }

        // 第2行: "-0.4C  Feel:-2.5C"
        if (temp) {
            ssd1306_draw_string(oled_handle, 0, CONTENT_START_Y + 14, (const uint8_t *)temp, 16, 1);
        }
        if (feels) {
            snprintf(buf, sizeof(buf), "Feel:%s", feels);
            ssd1306_draw_string(oled_handle, 55, CONTENT_START_Y + 16, (const uint8_t *)buf, 12, 1);
        }

        // 第3行: "Hum:65%  W:5km/h"
        if (humidity) {
            snprintf(buf, sizeof(buf), "Hum:%s", humidity);
            ssd1306_draw_string(oled_handle, 0, CONTENT_START_Y + 30, (const uint8_t *)buf, 12, 1);
        }
        if (wind) {
            snprintf(buf, sizeof(buf), "W:%s", wind);
            ssd1306_draw_string(oled_handle, 64, CONTENT_START_Y + 30, (const uint8_t *)buf, 12, 1);
        }

        // 第4行: "Cld:30%  1013hPa"
        if (cloud) {
            snprintf(buf, sizeof(buf), "Cld:%s", cloud);
            ssd1306_draw_string(oled_handle, 0, CONTENT_START_Y + 42, (const uint8_t *)buf, 12, 1);
        }
        if (pressure) {
            ssd1306_draw_string(oled_handle, 64, CONTENT_START_Y + 42, (const uint8_t *)pressure, 12, 1);
        }

        display_redraw_status();  // 重绘状态栏
        ssd1306_refresh_gram(oled_handle);
    }
}

void* display_get_handle(void)
{
    return oled_handle;
}

void display_refresh(void)
{
    if (oled_handle) {
        ssd1306_refresh_gram(oled_handle);
    }
}
