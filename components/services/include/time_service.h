#ifndef TIME_SERVICE_H
#define TIME_SERVICE_H

// 初始化时间服务（NTP同步）
void time_service_init(void);

// 获取当前时间字符串（格式：HH:MM:SS）
const char* time_service_get_time(void);

// 获取当前日期字符串（格式：YYYY-MM-DD）
const char* time_service_get_date(void);

// 在OLED上显示当前时间
void time_service_show(void);

#endif
