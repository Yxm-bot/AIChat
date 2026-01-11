#include "weather_service.h"
#include "display.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "cJSON.h"
#include <string.h>

static const char *TAG = "WEATHER";

#define LATITUDE  "39.9"
#define LONGITUDE "116.4"

static char response_buffer[1024];
static int response_len = 0;

static esp_err_t http_event_handler(esp_http_client_event_t *evt)
{
    if (evt->event_id == HTTP_EVENT_ON_DATA) {
        if (response_len + evt->data_len < sizeof(response_buffer) - 1) {
            memcpy(response_buffer + response_len, evt->data, evt->data_len);
            response_len += evt->data_len;
            response_buffer[response_len] = '\0';
        }
    }
    return ESP_OK;
}

static const char* weather_code_to_str(int code)
{
    if (code == 0) return "Sunny";
    if (code <= 3) return "Cloudy";
    if (code <= 49) return "Foggy";
    if (code <= 59) return "Drizzle";
    if (code <= 69) return "Rain";
    if (code <= 79) return "Snow";
    if (code <= 99) return "Storm";
    return "N/A";
}

int weather_service_get_location(weather_data_t *data, const char *lat, const char *lon)
{
    if (!data) return -1;

    response_len = 0;
    memset(response_buffer, 0, sizeof(response_buffer));

    // 初始化默认值
    strcpy(data->weather, "N/A");
    strcpy(data->temp, "N/A");
    strcpy(data->feels, "N/A");
    strcpy(data->humidity, "N/A");
    strcpy(data->wind, "N/A");
    strcpy(data->cloud, "N/A");
    strcpy(data->pressure, "N/A");

    // 构建URL
    char url[256];
    snprintf(url, sizeof(url),
        "http://api.open-meteo.com/v1/forecast?"
        "latitude=%s&longitude=%s"
        "&current=temperature_2m,apparent_temperature,relative_humidity_2m,"
        "weather_code,wind_speed_10m,cloud_cover,surface_pressure",
        lat, lon);

    esp_http_client_config_t config = {
        .url = url,
        .event_handler = http_event_handler,
        .timeout_ms = 10000,
    };

    esp_http_client_handle_t client = esp_http_client_init(&config);
    esp_err_t err = esp_http_client_perform(client);

    if (err == ESP_OK) {
        ESP_LOGI(TAG, "API Response: %s", response_buffer);
        cJSON *root = cJSON_Parse(response_buffer);
        if (root) {
            cJSON *cur = cJSON_GetObjectItem(root, "current");
            if (!cur) {
                ESP_LOGW(TAG, "No 'current' field in response");
            }
            if (cur) {
                cJSON *val;

                // 温度
                val = cJSON_GetObjectItem(cur, "temperature_2m");
                if (val) snprintf(data->temp, sizeof(data->temp), "%.1fC", val->valuedouble);

                // 体感温度
                val = cJSON_GetObjectItem(cur, "apparent_temperature");
                if (val) snprintf(data->feels, sizeof(data->feels), "%.1fC", val->valuedouble);

                // 湿度
                val = cJSON_GetObjectItem(cur, "relative_humidity_2m");
                if (val) snprintf(data->humidity, sizeof(data->humidity), "%d%%", val->valueint);

                // 风速
                val = cJSON_GetObjectItem(cur, "wind_speed_10m");
                if (val) snprintf(data->wind, sizeof(data->wind), "%.0fkm/h", val->valuedouble);

                // 云量
                val = cJSON_GetObjectItem(cur, "cloud_cover");
                if (val) snprintf(data->cloud, sizeof(data->cloud), "%d%%", val->valueint);

                // 气压
                val = cJSON_GetObjectItem(cur, "surface_pressure");
                if (val) snprintf(data->pressure, sizeof(data->pressure), "%.0fhPa", val->valuedouble);

                // 天气
                val = cJSON_GetObjectItem(cur, "weather_code");
                if (val) strcpy(data->weather, weather_code_to_str(val->valueint));
            }
            cJSON_Delete(root);
        }
        esp_http_client_cleanup(client);
        ESP_LOGI(TAG, "OK: %s %s Feel:%s", data->weather, data->temp, data->feels);
        return 0;
    }

    ESP_LOGE(TAG, "HTTP Err: %s", esp_err_to_name(err));
    esp_http_client_cleanup(client);
    return -1;
}

int weather_service_get(weather_data_t *data)
{
    return weather_service_get_location(data, LATITUDE, LONGITUDE);
}

void weather_service_show(void)
{
    weather_data_t data;
    if (weather_service_get(&data) == 0) {
        display_weather(data.weather, data.temp, data.humidity);
    } else {
        display_two_lines("Weather", "Error!");
    }
}
