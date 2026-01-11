#include "time_service.h"
#include "display.h"
#include "esp_sntp.h"
#include "esp_log.h"
#include <time.h>
#include <string.h>

static const char *TAG = "TIME";
static char time_str[16] = "00:00:00";
static char date_str[16] = "2026-01-01";

void time_service_init(void)
{
    ESP_LOGI(TAG, "初始化NTP时间服务...");

    // 设置时区为中国（东八区）
    setenv("TZ", "CST-8", 1);
    tzset();

    // 配置SNTP
    esp_sntp_setoperatingmode(SNTP_OPMODE_POLL);
    esp_sntp_setservername(0, "ntp.aliyun.com");      // 阿里云NTP
    esp_sntp_setservername(1, "pool.ntp.org");        // 备用
    esp_sntp_init();

    ESP_LOGI(TAG, "NTP时间服务初始化完成");
}

const char* time_service_get_time(void)
{
    time_t now;
    struct tm timeinfo;

    time(&now);
    localtime_r(&now, &timeinfo);

    // 格式: HH:MM:SS
    strftime(time_str, sizeof(time_str), "%H:%M:%S", &timeinfo);

    return time_str;
}

const char* time_service_get_date(void)
{
    time_t now;
    struct tm timeinfo;

    time(&now);
    localtime_r(&now, &timeinfo);

    // 格式: YYYY-MM-DD
    strftime(date_str, sizeof(date_str), "%Y-%m-%d", &timeinfo);

    return date_str;
}

void time_service_show(void)
{
    const char *date = time_service_get_date();
    const char *time = time_service_get_time();

    ESP_LOGI(TAG, "显示时间: %s %s", date, time);

    // 在OLED上显示
    display_two_lines(date, time);
}
