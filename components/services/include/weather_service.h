#ifndef WEATHER_SERVICE_H
#define WEATHER_SERVICE_H

// 天气数据结构（完整版）
typedef struct {
    char weather[12];      // 天气状况
    char temp[10];         // 温度
    char feels[10];        // 体感温度
    char humidity[8];      // 湿度
    char wind[10];         // 风速
    char cloud[8];         // 云量
    char pressure[10];     // 气压
} weather_data_t;

// 获取天气数据（指定经纬度）
int weather_service_get_location(weather_data_t *data, const char *lat, const char *lon);

// 获取天气数据（默认北京）
int weather_service_get(weather_data_t *data);

// 在OLED上显示天气
void weather_service_show(void);

#endif
