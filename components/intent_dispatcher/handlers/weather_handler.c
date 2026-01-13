/**
 * @file weather_handler.c
 * @brief 天气查询意图处理器
 *
 * 复用 weather_service 模块，提供天气、温度、湿度等查询
 */

#include "intent_handlers.h"
#include "weather_service.h"
#include "esp_log.h"
#include <string.h>

static const char *TAG = "WEATHER_HANDLER";

// 天气英文到中文映射
static const char* weather_to_chinese(const char *weather)
{
    if (strcmp(weather, "Sunny") == 0) return "晴天";
    if (strcmp(weather, "Cloudy") == 0) return "多云";
    if (strcmp(weather, "Foggy") == 0) return "有雾";
    if (strcmp(weather, "Drizzle") == 0) return "小雨";
    if (strcmp(weather, "Rain") == 0) return "下雨";
    if (strcmp(weather, "Snow") == 0) return "下雪";
    if (strcmp(weather, "Storm") == 0) return "暴风雨";
    return weather;
}

// 判断是否会下雨
static bool is_rainy(const char *weather)
{
    return (strcmp(weather, "Drizzle") == 0 ||
            strcmp(weather, "Rain") == 0 ||
            strcmp(weather, "Storm") == 0);
}

/**
 * @brief 天气查询意图处理器
 */
esp_err_t weather_intent_handler(const intent_result_t *result, intent_response_t *response)
{
    if (!result || !response) {
        return ESP_ERR_INVALID_ARG;
    }

    response->handled = true;

    // 获取天气数据
    weather_data_t data;
    if (weather_service_get(&data) != 0) {
        response->success = false;
        snprintf(response->tts_text, sizeof(response->tts_text), "抱歉，获取天气信息失败");
        snprintf(response->display_text, sizeof(response->display_text), "天气获取失败");
        ESP_LOGE(TAG, "Failed to get weather data");
        return ESP_FAIL;
    }

    response->success = true;
    const char *weather_cn = weather_to_chinese(data.weather);

    if (strcmp(result->action, "full") == 0) {
        // 完整天气查询
        snprintf(response->tts_text, sizeof(response->tts_text),
                 "今天%s，气温%s，湿度%s",
                 weather_cn, data.temp, data.humidity);
        snprintf(response->display_text, sizeof(response->display_text),
                 "%s %s", weather_cn, data.temp);
        ESP_LOGI(TAG, "Full weather: %s %s %s", weather_cn, data.temp, data.humidity);

    } else if (strcmp(result->action, "temp") == 0) {
        // 温度查询
        snprintf(response->tts_text, sizeof(response->tts_text),
                 "现在气温%s，体感温度%s", data.temp, data.feels);
        snprintf(response->display_text, sizeof(response->display_text),
                 "气温: %s", data.temp);
        ESP_LOGI(TAG, "Temperature: %s, feels: %s", data.temp, data.feels);

    } else if (strcmp(result->action, "rain") == 0) {
        // 下雨查询
        if (is_rainy(data.weather)) {
            snprintf(response->tts_text, sizeof(response->tts_text),
                     "今天%s，出门记得带伞", weather_cn);
        } else {
            snprintf(response->tts_text, sizeof(response->tts_text),
                     "今天是%s，不会下雨", weather_cn);
        }
        snprintf(response->display_text, sizeof(response->display_text),
                 "%s", weather_cn);
        ESP_LOGI(TAG, "Rain query: %s", data.weather);

    } else if (strcmp(result->action, "humidity") == 0) {
        // 湿度查询
        snprintf(response->tts_text, sizeof(response->tts_text),
                 "当前湿度%s", data.humidity);
        snprintf(response->display_text, sizeof(response->display_text),
                 "湿度: %s", data.humidity);
        ESP_LOGI(TAG, "Humidity: %s", data.humidity);

    } else {
        // 默认返回完整天气
        snprintf(response->tts_text, sizeof(response->tts_text),
                 "今天%s，气温%s", weather_cn, data.temp);
        snprintf(response->display_text, sizeof(response->display_text),
                 "%s %s", weather_cn, data.temp);
    }

    return ESP_OK;
}
