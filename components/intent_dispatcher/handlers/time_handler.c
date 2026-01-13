/**
 * @file time_handler.c
 * @brief 时间查询意图处理器
 *
 * 复用 time_service 模块，提供时间、日期、星期查询
 */

#include "intent_handlers.h"
#include "time_service.h"
#include "esp_log.h"
#include <string.h>
#include <time.h>

static const char *TAG = "TIME_HANDLER";

// 星期几的中文名称
static const char *weekday_names[] = {
    "星期日", "星期一", "星期二", "星期三",
    "星期四", "星期五", "星期六"
};

/**
 * @brief 获取当前星期几
 * @return 星期几字符串
 */
static const char* get_weekday_str(void)
{
    time_t now;
    struct tm timeinfo;
    time(&now);
    localtime_r(&now, &timeinfo);
    return weekday_names[timeinfo.tm_wday];
}

/**
 * @brief 格式化时间为口语化表达
 * @param time_str 时间字符串 "HH:MM:SS"
 * @param buf 输出缓冲区
 * @param buf_size 缓冲区大小
 */
static void format_time_spoken(const char *time_str, char *buf, size_t buf_size)
{
    int hour = 0, minute = 0;
    sscanf(time_str, "%d:%d", &hour, &minute);

    const char *period = "";
    if (hour < 6) {
        period = "凌晨";
    } else if (hour < 12) {
        period = "上午";
    } else if (hour == 12) {
        period = "中午";
    } else if (hour < 18) {
        period = "下午";
        hour -= 12;
    } else {
        period = "晚上";
        hour -= 12;
    }

    if (minute == 0) {
        snprintf(buf, buf_size, "现在是%s%d点整", period, hour);
    } else {
        snprintf(buf, buf_size, "现在是%s%d点%d分", period, hour, minute);
    }
}

/**
 * @brief 格式化日期为口语化表达
 * @param date_str 日期字符串 "YYYY-MM-DD"
 * @param buf 输出缓冲区
 * @param buf_size 缓冲区大小
 */
static void format_date_spoken(const char *date_str, char *buf, size_t buf_size)
{
    int year = 0, month = 0, day = 0;
    sscanf(date_str, "%d-%d-%d", &year, &month, &day);
    snprintf(buf, buf_size, "今天是%d年%d月%d日", year, month, day);
}

/**
 * @brief 时间查询意图处理器
 */
esp_err_t time_intent_handler(const intent_result_t *result, intent_response_t *response)
{
    if (!result || !response) {
        return ESP_ERR_INVALID_ARG;
    }

    response->handled = true;
    response->success = true;

    if (strcmp(result->action, "time") == 0) {
        // 时间查询
        const char *time_str = time_service_get_time();
        format_time_spoken(time_str, response->tts_text, sizeof(response->tts_text));
        snprintf(response->display_text, sizeof(response->display_text), "%s", time_str);
        ESP_LOGI(TAG, "Time query: %s", time_str);

    } else if (strcmp(result->action, "date") == 0) {
        // 日期查询
        const char *date_str = time_service_get_date();
        format_date_spoken(date_str, response->tts_text, sizeof(response->tts_text));
        snprintf(response->display_text, sizeof(response->display_text), "%s", date_str);
        ESP_LOGI(TAG, "Date query: %s", date_str);

    } else if (strcmp(result->action, "weekday") == 0) {
        // 星期查询
        const char *weekday = get_weekday_str();
        snprintf(response->tts_text, sizeof(response->tts_text), "今天是%s", weekday);
        snprintf(response->display_text, sizeof(response->display_text), "%s", weekday);
        ESP_LOGI(TAG, "Weekday query: %s", weekday);

    } else {
        // 未知动作，返回完整时间信息
        const char *time_str = time_service_get_time();
        const char *date_str = time_service_get_date();
        const char *weekday = get_weekday_str();
        snprintf(response->tts_text, sizeof(response->tts_text),
                 "现在是%s，%s", time_str, weekday);
        snprintf(response->display_text, sizeof(response->display_text),
                 "%s %s", date_str, time_str);
    }

    return ESP_OK;
}
