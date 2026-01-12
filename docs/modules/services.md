# services 模块

包含 time_service 和 weather_service 两个子服务。

---

## time_service

### 功能
NTP时间同步服务，提供系统时间获取。

### 接口

| 函数 | 说明 |
|------|------|
| `time_service_init()` | 初始化NTP同步 |
| `time_service_get_time()` | 获取时间字符串（HH:MM:SS） |
| `time_service_get_date()` | 获取日期字符串（YYYY-MM-DD） |
| `time_service_show()` | 在OLED显示当前时间 |

### 使用示例

```c
time_service_init();
const char *time = time_service_get_time();  // "14:30:25"
const char *date = time_service_get_date();  // "2024-01-15"
```

---

## weather_service

### 功能
天气信息获取服务，基于Open-Meteo API。

### 数据结构

```c
typedef struct {
    char weather[12];    // 天气状况
    char temp[10];       // 温度
    char feels[10];      // 体感温度
    char humidity[8];    // 湿度
    char wind[10];       // 风速
    char cloud[8];       // 云量
    char pressure[10];   // 气压
} weather_data_t;
```

### 接口

| 函数 | 说明 |
|------|------|
| `weather_service_get(data)` | 获取天气（默认北京） |
| `weather_service_get_location(data, lat, lon)` | 获取指定经纬度天气 |
| `weather_service_show()` | 在OLED显示天气 |

### 使用示例

```c
weather_data_t weather;
if (weather_service_get(&weather) == 0) {
    printf("温度: %s, 天气: %s\n", weather.temp, weather.weather);
}

// 指定位置（上海）
weather_service_get_location(&weather, "31.23", "121.47");
```

---

## 依赖
- esp_sntp (time_service)
- esp_http_client (weather_service)
- display
