#include "web_server.h"
#include "wifi.h"
#include "time_service.h"
#include "weather_service.h"
#include "display.h"
#include "chat_service.h"
#include "api_storage.h"
#include "chat_page.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_chip_info.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_flash.h"
#include "freertos/FreeRTOS.h"
#include "freertos/timers.h"
#include "cJSON.h"
#include <stdlib.h>
#include <string.h>

static const char *TAG = "WEB";

// 城市经纬度表
typedef struct {
    const char *name;
    const char *lat;
    const char *lon;
} city_info_t;

static const city_info_t cities[] = {
    {"Beijing",   "39.9",  "116.4"},
    {"Shanghai",  "31.2",  "121.5"},
    {"Guangzhou", "23.1",  "113.3"},
    {"Shenzhen",  "22.5",  "114.1"},
    {"Hangzhou",  "30.3",  "120.2"},
    {"Chengdu",   "30.7",  "104.1"},
    {"Wuhan",     "30.6",  "114.3"},
    {"Xian",      "34.3",  "108.9"},
};

// WiFi配置页面 HTML
static const char *WIFI_CONFIG_PAGE =
"<!DOCTYPE html><html><head>"
"<meta charset='UTF-8'>"
"<meta name='viewport' content='width=device-width,initial-scale=1'>"
"<title>WiFi Setup</title>"
"<style>"
"body{font-family:Arial;background:#1a1a2e;color:#fff;padding:20px;margin:0}"
"h1{color:#0f8;text-align:center}"
".card{background:#16213e;border-radius:10px;padding:20px;margin:15px 0}"
"input{width:100%;padding:12px;margin:8px 0;border:none;border-radius:8px;font-size:16px;box-sizing:border-box}"
".btn{width:100%;padding:15px;font-size:18px;border:none;border-radius:8px;cursor:pointer;margin-top:10px}"
".btn-green{background:#0f8;color:#000}"
".btn-orange{background:#ff9800;color:#000}"
".btn-red{background:#f44;color:#fff}"
".tip{color:#888;font-size:12px;margin-top:10px;line-height:1.6}"
"#r{text-align:center;padding:15px;margin-top:15px;border-radius:8px;display:none}"
"</style></head><body>"
"<h1>ESP32 WiFi Setup</h1>"
"<div class='card'>"
"<input type='text' id='s' placeholder='WiFi Name'>"
"<input type='password' id='p' placeholder='Password'>"
"<button class='btn btn-green' onclick='go()'>Connect Now</button>"
"<button class='btn btn-orange' onclick='saveReboot()'>Save & Reboot</button>"
"<button class='btn btn-red' onclick='clearWifi()'>Clear Saved WiFi</button>"
"<div class='tip'>Connect Now: Connect immediately<br>"
"Save & Reboot: Save and reboot (for hotspot)<br>"
"Clear Saved WiFi: Delete saved config</div>"
"</div>"
"<div id='r'></div>"
"<script>"
"function go(){"
"var s=document.getElementById('s').value;"
"var p=document.getElementById('p').value;"
"var r=document.getElementById('r');"
"if(!s){alert('Enter WiFi name');return;}"
"r.style.display='block';"
"r.style.background='#4fc3f7';"
"r.innerHTML='Connecting...';"
"fetch('/wifi_connect?ssid='+encodeURIComponent(s)+'&pass='+encodeURIComponent(p))"
".then(function(x){return x.json();})"
".then(function(d){"
"if(d.success){"
"r.style.background='#0f8';"
"r.innerHTML='OK!<br><br>1. Connect phone to: '+s+'<br>2. Click: <a href=http://'+d.ip+' style=color:#000;font-size:20px>http://'+d.ip+'</a>';"
"}else{"
"r.style.background='#f44';"
"r.innerHTML='Failed! Check password.';}"
"})"
".catch(function(e){"
"r.style.background='#f44';"
"r.innerHTML='Error: '+e;});"
"}"
"function saveReboot(){"
"var s=document.getElementById('s').value;"
"var p=document.getElementById('p').value;"
"var r=document.getElementById('r');"
"if(!s){alert('Enter WiFi name');return;}"
"r.style.display='block';"
"r.style.background='#ff9800';"
"r.innerHTML='Saving config...';"
"fetch('/wifi_save_reboot?ssid='+encodeURIComponent(s)+'&pass='+encodeURIComponent(p))"
".then(function(x){return x.json();})"
".then(function(d){"
"if(d.success){"
"r.style.background='#0f8';"
"r.innerHTML='Saved! ESP32 rebooting...<br><br>Now enable your mobile hotspot:<br><b>'+s+'</b><br><br>ESP32 will connect automatically.';"
"}else{"
"r.style.background='#f44';"
"r.innerHTML='Failed to save config!';}"
"})"
".catch(function(e){"
"r.style.background='#f44';"
"r.innerHTML='Error: '+e;});"
"}"
"function clearWifi(){"
"if(!confirm('Clear saved WiFi config?'))return;"
"var r=document.getElementById('r');"
"r.style.display='block';"
"r.style.background='#4fc3f7';"
"r.innerHTML='Clearing...';"
"fetch('/wifi_clear')"
".then(function(x){return x.json();})"
".then(function(d){"
"r.style.background='#0f8';"
"r.innerHTML='WiFi config cleared!';"
"})"
".catch(function(e){"
"r.style.background='#f44';"
"r.innerHTML='Error: '+e;});"
"}"
"</script></body></html>";

// 控制页面 HTML - App风格界面
static const char *HTML_PAGE =
"<!DOCTYPE html><html><head>"
"<meta charset='UTF-8'>"
"<meta name='viewport' content='width=device-width,initial-scale=1,user-scalable=no'>"
"<title>ESP32 Control</title>"
"<style>"
"*{box-sizing:border-box;margin:0;padding:0}"
"body{font-family:Arial;background:#0d1b2a;color:#fff;padding-bottom:60px}"
".header{background:#1a1a2e;padding:15px;text-align:center;position:sticky;top:0;z-index:10}"
".header h1{color:#0f8;font-size:18px}"
".page{display:none;padding:15px;min-height:calc(100vh - 120px)}"
".page.active{display:block}"
".card{background:#16213e;border-radius:12px;padding:15px;margin-bottom:15px}"
".card h3{color:#4fc3f7;font-size:14px;margin-bottom:12px;display:flex;align-items:center;gap:8px}"
".card h3 i{font-size:16px}"
".row{display:flex;justify-content:space-between;padding:10px 0;border-bottom:1px solid #0d1b2a}"
".row:last-child{border:none}"
".row .label{color:#888;font-size:13px}"
".row .value{color:#fff;font-size:13px;text-align:right}"
".btn{width:100%;padding:14px;font-size:15px;border:none;border-radius:10px;cursor:pointer;margin-top:10px}"
".btn-green{background:#0f8;color:#000}"
".btn-red{background:#f44;color:#fff}"
".btn-blue{background:#4fc3f7;color:#000}"
".btn-orange{background:#ff9800;color:#000}"
"select{width:100%;padding:12px;font-size:14px;border-radius:8px;border:none;margin-bottom:10px}"
".info-box{background:#0d1b2a;padding:12px;border-radius:8px;font-size:12px;line-height:1.8;white-space:pre-line}"
".status-dot{width:8px;height:8px;border-radius:50%;display:inline-block;margin-right:6px}"
".status-dot.on{background:#0f8}"
".status-dot.off{background:#f44}"
".nav{position:fixed;bottom:0;left:0;right:0;background:#1a1a2e;display:flex;border-top:1px solid #16213e}"
".nav-item{flex:1;padding:12px 0;text-align:center;color:#888;font-size:11px;cursor:pointer}"
".nav-item.active{color:#0f8}"
".nav-item i{font-size:20px;display:block;margin-bottom:4px}"
".welcome{text-align:center;padding:40px 20px}"
".welcome h2{color:#0f8;font-size:28px;margin-bottom:10px}"
".welcome p{color:#888;font-size:14px}"
".icon{font-style:normal}"
".modal{display:none;position:fixed;top:0;left:0;right:0;bottom:0;background:rgba(0,0,0,0.8);z-index:100;align-items:center;justify-content:center}"
".modal.show{display:flex}"
".modal-box{background:#16213e;border-radius:12px;padding:25px;margin:20px;text-align:center;max-width:320px}"
".modal-box h3{color:#0f8;margin-bottom:15px}"
".modal-box p{color:#fff;font-size:14px;line-height:1.8;margin-bottom:15px}"
".modal-box a{color:#4fc3f7;font-size:18px;font-weight:bold}"
".modal-box .steps{text-align:left;color:#888;font-size:13px;margin:15px 0}"
"</style></head><body>"

"<div id='modal' class='modal'><div class='modal-box'>"
"<h3>Switched to AP Mode</h3>"
"<div class='steps'>1. Connect phone to WiFi:<br><b style='color:#fff'>ESP32-Setup</b><br>Password: <b style='color:#fff'>12345678</b></div>"
"<p>2. Open config page:</p>"
"<a href='http://192.168.4.1'>http://192.168.4.1</a>"
"</div></div>"

"<div class='header'><h1>ESP32-S3</h1></div>"

"<div id='p1' class='page active'>"
"<div class='welcome'><h2>Hello</h2><p>Welcome to ESP32-S3 Control Panel</p></div>"
"<div class='card'><h3><i class='icon'>&#128225;</i> Device Status</h3>"
"<div class='row'><span class='label'>WiFi</span><span class='value' id='home-wifi'>--</span></div>"
"<div class='row'><span class='label'>IP Address</span><span class='value' id='home-ip'>--</span></div>"
"<div class='row'><span class='label'>Uptime</span><span class='value' id='home-uptime'>--</span></div>"
"</div></div>"

"<div id='p2' class='page'>"
"<div class='card'><h3><i class='icon'>&#127780;</i> Weather</h3>"
"<select id='city'>"
"<option value='0'>Beijing</option>"
"<option value='1'>Shanghai</option>"
"<option value='2'>Guangzhou</option>"
"<option value='3'>Shenzhen</option>"
"<option value='4'>Hangzhou</option>"
"<option value='5'>Chengdu</option>"
"<option value='6'>Wuhan</option>"
"<option value='7'>Xian</option>"
"</select>"
"<button class='btn btn-blue' onclick='getWeather()'>Get Weather</button>"
"<div class='info-box' id='weather-box'>Select city and click button</div>"
"</div></div>"

// Chat page (p3) - injected from chat_page.h
CHAT_PAGE_SCRIPT

"<div id='p4' class='page'>"
"<div class='card'><h3><i class='icon'>&#128246;</i> Network</h3>"
"<div class='row'><span class='label'>WiFi Name</span><span class='value' id='net-ssid'>--</span></div>"
"<div class='row'><span class='label'>IP Address</span><span class='value' id='net-ip'>--</span></div>"
"<div class='row'><span class='label'>Signal (RSSI)</span><span class='value' id='net-rssi'>--</span></div>"
"<button class='btn btn-orange' onclick='disconnect()'>Switch Network</button>"
"</div>"
"<div class='card'><h3><i class='icon'>&#128187;</i> Device Info</h3>"
"<div class='row'><span class='label'>Chip Model</span><span class='value' id='sys-chip'>--</span></div>"
"<div class='row'><span class='label'>CPU Cores</span><span class='value' id='sys-cores'>--</span></div>"
"<div class='row'><span class='label'>Flash Size</span><span class='value' id='sys-flash'>--</span></div>"
"</div>"
"<div class='card'><h3><i class='icon'>&#128200;</i> Memory</h3>"
"<div class='row'><span class='label'>Free Heap</span><span class='value' id='sys-heap'>--</span></div>"
"<div class='row'><span class='label'>Min Free Heap</span><span class='value' id='sys-minheap'>--</span></div>"
"<div class='row'><span class='label'>Uptime</span><span class='value' id='sys-uptime'>--</span></div>"
"</div></div>"

"<div class='nav'>"
"<div class='nav-item active' onclick='showPage(1)'><i class='icon'>&#127968;</i>Home</div>"
"<div class='nav-item' onclick='showPage(2)'><i class='icon'>&#127780;</i>Weather</div>"
"<div class='nav-item' onclick='showPage(3)'><i class='icon'>&#128172;</i>Chat</div>"
"<div class='nav-item' onclick='showPage(4)'><i class='icon'>&#9881;</i>Settings</div>"
"</div>"

"<script>"
// Chat page JavaScript
CHAT_PAGE_JS

"function showPage(n){"
"document.querySelectorAll('.page').forEach(function(p){p.classList.remove('active')});"
"document.getElementById('p'+n).classList.add('active');"
"document.querySelectorAll('.nav-item').forEach(function(i,idx){i.classList.toggle('active',idx==n-1)});"
"if(n==1)loadHome();if(n==3)loadChat();if(n==4)loadSettings();}"

"function loadHome(){"
"fetch('/api/network').then(function(r){return r.json()}).then(function(d){"
"document.getElementById('home-wifi').innerText=d.ssid||'--';"
"document.getElementById('home-ip').innerText=d.ip||'--';});"
"fetch('/api/system').then(function(r){return r.json()}).then(function(d){"
"document.getElementById('home-uptime').innerText=d.uptime||'--';});}"

"function loadSettings(){"
"fetch('/api/network').then(function(r){return r.json()}).then(function(d){"
"document.getElementById('net-ssid').innerText=d.ssid||'--';"
"document.getElementById('net-ip').innerText=d.ip||'--';"
"document.getElementById('net-rssi').innerText=d.rssi?d.rssi+'dBm':'--';});"
"fetch('/api/system').then(function(r){return r.json()}).then(function(d){"
"document.getElementById('sys-chip').innerText=d.chip||'--';"
"document.getElementById('sys-cores').innerText=d.cores||'--';"
"document.getElementById('sys-flash').innerText=d.flash||'--';"
"document.getElementById('sys-heap').innerText=d.heap||'--';"
"document.getElementById('sys-minheap').innerText=d.minheap||'--';"
"document.getElementById('sys-uptime').innerText=d.uptime||'--';});}"

"function getWeather(){"
"var box=document.getElementById('weather-box');"
"box.innerText='Loading...';"
"fetch('/info?city='+document.getElementById('city').value)"
".then(function(r){return r.text()}).then(function(t){box.innerText=t;});}"

"function disconnect(){"
"if(confirm('Disconnect WiFi and switch to AP mode?')){"
"fetch('/api/disconnect').then(function(){"
"document.getElementById('modal').classList.add('show');});}}"

"loadHome();"
"</script></body></html>";

// 主页处理（根据WiFi状态显示不同页面）
static esp_err_t root_handler(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html");

    // 如果是AP模式，显示配网页面
    if (wifi_get_state() == WIFI_MODE_AP_ACTIVE) {
        httpd_resp_send(req, WIFI_CONFIG_PAGE, strlen(WIFI_CONFIG_PAGE));
    } else {
        // STA模式，显示控制页面
        httpd_resp_send(req, HTML_PAGE, strlen(HTML_PAGE));
    }
    return ESP_OK;
}

// URL解码函数
static void url_decode(char *dst, const char *src, size_t dst_size)
{
    char a, b;
    size_t i = 0;
    while (*src && i < dst_size - 1) {
        if (*src == '%' && src[1] && src[2]) {
            a = src[1];
            b = src[2];
            a = (a >= 'A') ? ((a & 0xDF) - 'A' + 10) : (a - '0');
            b = (b >= 'A') ? ((b & 0xDF) - 'A' + 10) : (b - '0');
            dst[i++] = (a << 4) | b;
            src += 3;
        } else if (*src == '+') {
            dst[i++] = ' ';
            src++;
        } else {
            dst[i++] = *src++;
        }
    }
    dst[i] = '\0';
}

// WiFi连接处理
static esp_err_t wifi_connect_handler(httpd_req_t *req)
{
    char param[128];
    char ssid_raw[33] = {0};
    char pass_raw[65] = {0};
    char ssid[33] = {0};
    char pass[65] = {0};

    if (httpd_req_get_url_query_str(req, param, sizeof(param)) == ESP_OK) {
        httpd_query_key_value(param, "ssid", ssid_raw, sizeof(ssid_raw));
        httpd_query_key_value(param, "pass", pass_raw, sizeof(pass_raw));

        // URL解码
        url_decode(ssid, ssid_raw, sizeof(ssid));
        url_decode(pass, pass_raw, sizeof(pass));
    }

    ESP_LOGI(TAG, "收到配网请求: SSID=%s", ssid);

    // 在OLED上显示
    display_two_lines("Connecting...", ssid);

    // 尝试连接
    httpd_resp_set_type(req, "application/json");

    if (wifi_connect(ssid, pass)) {
        char response[128];
        snprintf(response, sizeof(response),
                 "{\"success\":true,\"ip\":\"%s\"}", wifi_get_ip());
        httpd_resp_sendstr(req, response);

        // 设置状态栏IP并显示
        display_set_status_ip(wifi_get_ip());
        display_two_lines("Connected!", wifi_get_ip());
        ESP_LOGI(TAG, "配网成功: %s", wifi_get_ip());

        // 延迟关闭AP热点（让响应先发完）
        wifi_close_ap_later();
    } else {
        httpd_resp_sendstr(req, "{\"success\":false}");
        display_two_lines("WiFi Failed!", "Check password");
        ESP_LOGE(TAG, "配网失败");
    }

    return ESP_OK;
}

// 时间+天气合并显示
static esp_err_t info_handler(httpd_req_t *req)
{

    // 解析城市参数
    int city_idx = 0;
    char param[32];
    if (httpd_req_get_url_query_str(req, param, sizeof(param)) == ESP_OK) {
        char value[8];
        if (httpd_query_key_value(param, "city", value, sizeof(value)) == ESP_OK) {
            city_idx = atoi(value);
            if (city_idx < 0 || city_idx >= 8) city_idx = 0;
        }
    }
    const char *city_name = cities[city_idx].name;
    const char *lat = cities[city_idx].lat;
    const char *lon = cities[city_idx].lon;

    // 显示加载中
    display_two_lines("Loading...", city_name);

    // 获取时间
    const char *date_str = time_service_get_date();
    const char *time_str = time_service_get_time();

    // 获取天气（使用选择的城市）
    weather_data_t w;
    int ok = (weather_service_get_location(&w, lat, lon) == 0);

    // 在OLED上显示
    if (ok) {
        display_full_weather(date_str, time_str,
                             w.weather, w.temp, w.feels,
                             w.humidity, w.wind, w.cloud, w.pressure);
    } else {
        display_two_lines("Weather", "Error!");
    }

    // 返回给网页
    char response[300];
    if (ok) {
        snprintf(response, sizeof(response),
                 "City: %s\nDate: %s\nTime: %s\n"
                 "Weather: %s\nTemp: %s\nFeels: %s\n"
                 "Humidity: %s\nWind: %s\nCloud: %s\nPressure: %s",
                 city_name, date_str, time_str,
                 w.weather, w.temp, w.feels,
                 w.humidity, w.wind, w.cloud, w.pressure);
    } else {
        snprintf(response, sizeof(response),
                 "City: %s\nDate: %s\nTime: %s\nWeather: Error",
                 city_name, date_str, time_str);
    }
    httpd_resp_sendstr(req, response);

    ESP_LOGI(TAG, "Web: Show Info - %s", city_name);
    return ESP_OK;
}

// 系统信息API
static esp_err_t api_system_handler(httpd_req_t *req)
{
    esp_chip_info_t chip_info;
    esp_chip_info(&chip_info);

    uint32_t heap = esp_get_free_heap_size();
    uint32_t min_heap = esp_get_minimum_free_heap_size();
    int64_t uptime_us = esp_timer_get_time();
    int uptime_sec = (int)(uptime_us / 1000000);
    int hours = uptime_sec / 3600;
    int mins = (uptime_sec % 3600) / 60;
    int secs = uptime_sec % 60;

    // 获取Flash大小
    uint32_t flash_size = 0;
    esp_flash_get_size(NULL, &flash_size);

    const char *chip_model = "ESP32-S3";
    if (chip_info.model == CHIP_ESP32) chip_model = "ESP32";
    else if (chip_info.model == CHIP_ESP32S2) chip_model = "ESP32-S2";
    else if (chip_info.model == CHIP_ESP32C3) chip_model = "ESP32-C3";

    char response[256];
    snprintf(response, sizeof(response),
             "{\"chip\":\"%s\",\"cores\":%d,\"flash\":\"%luMB\","
             "\"heap\":\"%luKB\",\"minheap\":\"%luKB\","
             "\"uptime\":\"%dh %dm %ds\"}",
             chip_model, chip_info.cores,
             (unsigned long)(flash_size / (1024 * 1024)),
             (unsigned long)(heap / 1024), (unsigned long)(min_heap / 1024),
             hours, mins, secs);

    httpd_resp_set_type(req, "application/json");
    httpd_resp_sendstr(req, response);
    return ESP_OK;
}

// 网络信息API
static esp_err_t api_network_handler(httpd_req_t *req)
{
    char response[128];
    snprintf(response, sizeof(response),
             "{\"ssid\":\"%s\",\"ip\":\"%s\",\"rssi\":%d}",
             wifi_get_ssid(), wifi_get_ip(), wifi_get_rssi());

    httpd_resp_set_type(req, "application/json");
    httpd_resp_sendstr(req, response);
    return ESP_OK;
}

// 断开WiFi任务
static void disconnect_task(void *arg)
{
    // 等待HTTP响应发送完成
    vTaskDelay(pdMS_TO_TICKS(1000));

    ESP_LOGI(TAG, "执行断开WiFi任务...");
    wifi_disconnect_and_start_ap();
    display_ap_mode("ESP32-Setup", "12345678", wifi_get_ap_ip());
    ESP_LOGI(TAG, "已切换到AP模式");

    vTaskDelete(NULL);  // 删除自己
}

// 断开WiFi API
static esp_err_t api_disconnect_handler(httpd_req_t *req)
{
    ESP_LOGI(TAG, "收到断开WiFi请求");

    httpd_resp_set_type(req, "application/json");
    httpd_resp_sendstr(req, "{\"status\":\"ok\"}");

    // 在OLED上显示
    display_two_lines("Switching to", "AP Mode...");

    // 创建任务执行断开操作（避免定时器栈不足的问题）
    xTaskCreate(disconnect_task, "disconnect", 4096, NULL, 5, NULL);

    return ESP_OK;
}

// 重启任务
static void reboot_task(void *arg)
{
    // 等待HTTP响应发送完成
    vTaskDelay(pdMS_TO_TICKS(1000));

    ESP_LOGI(TAG, "执行重启...");
    esp_restart();

    vTaskDelete(NULL);
}

// 清除WiFi配置 API
static esp_err_t wifi_clear_handler(httpd_req_t *req)
{
    ESP_LOGI(TAG, "收到清除WiFi配置请求");

    wifi_clear_config();

    httpd_resp_set_type(req, "application/json");
    httpd_resp_sendstr(req, "{\"success\":true}");

    ESP_LOGI(TAG, "WiFi配置已清除");
    return ESP_OK;
}

// 保存WiFi配置并重启 API
static esp_err_t wifi_save_reboot_handler(httpd_req_t *req)
{
    char param[128];
    char ssid_raw[33] = {0};
    char pass_raw[65] = {0};
    char ssid[33] = {0};
    char pass[65] = {0};

    if (httpd_req_get_url_query_str(req, param, sizeof(param)) == ESP_OK) {
        ESP_LOGI(TAG, "原始查询参数: %s", param);
        httpd_query_key_value(param, "ssid", ssid_raw, sizeof(ssid_raw));
        httpd_query_key_value(param, "pass", pass_raw, sizeof(pass_raw));
        ESP_LOGI(TAG, "URL编码: ssid_raw=[%s] pass_raw=[%s]", ssid_raw, pass_raw);

        // URL解码
        url_decode(ssid, ssid_raw, sizeof(ssid));
        url_decode(pass, pass_raw, sizeof(pass));
    }

    ESP_LOGI(TAG, "=== Save&Reboot请求 ===");
    ESP_LOGI(TAG, "解码后: SSID=[%s] 密码长度=%d 密码=[%s]", ssid, strlen(pass), pass);

    httpd_resp_set_type(req, "application/json");

    if (wifi_save_config_only(ssid, pass)) {
        // 在OLED上显示
        display_two_lines("Config Saved", "Rebooting...");

        httpd_resp_sendstr(req, "{\"success\":true}");

        // 创建任务执行重启
        xTaskCreate(reboot_task, "reboot", 2048, NULL, 5, NULL);
    } else {
        httpd_resp_sendstr(req, "{\"success\":false}");
        display_two_lines("Save Failed!", "Check input");
    }

    return ESP_OK;
}

// ============ Chat API Handlers ============

// POST /api/chat - Send chat message
static esp_err_t api_chat_handler(httpd_req_t *req)
{
    // Read POST body
    char content[512] = {0};
    int received = httpd_req_recv(req, content, sizeof(content) - 1);
    if (received <= 0) {
        httpd_resp_set_type(req, "application/json");
        httpd_resp_sendstr(req, "{\"success\":false,\"error\":\"No data received\"}");
        return ESP_OK;
    }

    ESP_LOGI(TAG, "Chat request: %s", content);

    // Parse JSON
    cJSON *json = cJSON_Parse(content);
    if (!json) {
        httpd_resp_set_type(req, "application/json");
        httpd_resp_sendstr(req, "{\"success\":false,\"error\":\"Invalid JSON\"}");
        return ESP_OK;
    }

    cJSON *message = cJSON_GetObjectItem(json, "message");
    if (!message || !cJSON_IsString(message)) {
        cJSON_Delete(json);
        httpd_resp_set_type(req, "application/json");
        httpd_resp_sendstr(req, "{\"success\":false,\"error\":\"Missing message field\"}");
        return ESP_OK;
    }

    // Check if service is ready
    if (!chat_service_is_ready()) {
        cJSON_Delete(json);
        httpd_resp_set_type(req, "application/json");
        httpd_resp_sendstr(req, "{\"success\":false,\"error\":\"API key not configured\"}");
        return ESP_OK;
    }

    // Send to chat service
    chat_response_t response;
    esp_err_t err = chat_service_send(message->valuestring, &response);
    cJSON_Delete(json);

    // Build response JSON
    cJSON *resp_json = cJSON_CreateObject();
    cJSON_AddBoolToObject(resp_json, "success", response.success);

    if (response.success) {
        cJSON_AddStringToObject(resp_json, "response", response.full_response);
        cJSON_AddStringToObject(resp_json, "oled_text", response.oled_text);
    } else {
        cJSON_AddStringToObject(resp_json, "error", response.full_response);
    }

    char *resp_str = cJSON_PrintUnformatted(resp_json);
    cJSON_Delete(resp_json);

    httpd_resp_set_type(req, "application/json");
    httpd_resp_sendstr(req, resp_str);
    free(resp_str);

    return ESP_OK;
}

// POST /api/apikey - Save API key
static esp_err_t api_apikey_handler(httpd_req_t *req)
{
    char content[256] = {0};
    int received = httpd_req_recv(req, content, sizeof(content) - 1);
    if (received <= 0) {
        httpd_resp_set_type(req, "application/json");
        httpd_resp_sendstr(req, "{\"success\":false,\"error\":\"No data\"}");
        return ESP_OK;
    }

    cJSON *json = cJSON_Parse(content);
    if (!json) {
        httpd_resp_set_type(req, "application/json");
        httpd_resp_sendstr(req, "{\"success\":false,\"error\":\"Invalid JSON\"}");
        return ESP_OK;
    }

    cJSON *key = cJSON_GetObjectItem(json, "key");
    if (!key || !cJSON_IsString(key) || strlen(key->valuestring) == 0) {
        cJSON_Delete(json);
        httpd_resp_set_type(req, "application/json");
        httpd_resp_sendstr(req, "{\"success\":false,\"error\":\"Invalid key\"}");
        return ESP_OK;
    }

    esp_err_t err = chat_service_set_api_key(key->valuestring);
    cJSON_Delete(json);

    httpd_resp_set_type(req, "application/json");
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "API key saved successfully");
        httpd_resp_sendstr(req, "{\"success\":true}");
    } else {
        httpd_resp_sendstr(req, "{\"success\":false,\"error\":\"Save failed\"}");
    }

    return ESP_OK;
}

// GET /api/apikey/status - Check if API key exists
static esp_err_t api_apikey_status_handler(httpd_req_t *req)
{
    bool has_key = chat_service_has_api_key();

    char response[64];
    snprintf(response, sizeof(response), "{\"has_key\":%s}", has_key ? "true" : "false");

    httpd_resp_set_type(req, "application/json");
    httpd_resp_sendstr(req, response);
    return ESP_OK;
}

// POST /api/chat/clear - Clear chat history
static esp_err_t api_chat_clear_handler(httpd_req_t *req)
{
    chat_service_clear_history();

    httpd_resp_set_type(req, "application/json");
    httpd_resp_sendstr(req, "{\"success\":true}");
    ESP_LOGI(TAG, "Chat history cleared");
    return ESP_OK;
}

// GET /api/chat/history - Get chat history
static esp_err_t api_chat_history_handler(httpd_req_t *req)
{
    char buffer[2048] = {0};
    chat_service_get_history_json(buffer, sizeof(buffer));

    httpd_resp_set_type(req, "application/json");
    httpd_resp_sendstr(req, buffer);
    return ESP_OK;
}

// ============ Provider API Handlers ============

// GET /api/provider/list - Get available providers
static esp_err_t api_provider_list_handler(httpd_req_t *req)
{
    // Build JSON response with available providers
    cJSON *root = cJSON_CreateObject();
    cJSON *providers = cJSON_CreateArray();

    // Qianwen
    cJSON *qianwen = cJSON_CreateObject();
    cJSON_AddNumberToObject(qianwen, "id", AI_PROVIDER_QIANWEN);
    cJSON_AddStringToObject(qianwen, "name", "Qianwen");
    cJSON_AddStringToObject(qianwen, "display", "通义千问");
    cJSON_AddItemToArray(providers, qianwen);

    // DeepSeek
    cJSON *deepseek = cJSON_CreateObject();
    cJSON_AddNumberToObject(deepseek, "id", AI_PROVIDER_DEEPSEEK);
    cJSON_AddStringToObject(deepseek, "name", "DeepSeek");
    cJSON_AddStringToObject(deepseek, "display", "DeepSeek");
    cJSON_AddItemToArray(providers, deepseek);

    cJSON_AddItemToObject(root, "providers", providers);

    char *resp_str = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);

    httpd_resp_set_type(req, "application/json");
    httpd_resp_sendstr(req, resp_str);
    free(resp_str);

    return ESP_OK;
}

// GET /api/provider/current - Get current provider and model
static esp_err_t api_provider_current_handler(httpd_req_t *req)
{
    ai_provider_type_t current = chat_service_get_current_provider();
    const char *name = chat_service_get_provider_name();
    const char *model = chat_service_get_current_model();

    cJSON *root = cJSON_CreateObject();
    cJSON_AddNumberToObject(root, "provider", current);
    cJSON_AddStringToObject(root, "name", name);
    cJSON_AddStringToObject(root, "model", model);

    char *resp_str = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);

    httpd_resp_set_type(req, "application/json");
    httpd_resp_sendstr(req, resp_str);
    free(resp_str);

    return ESP_OK;
}

// GET /api/provider/models?provider=X - Get models for specified provider
static esp_err_t api_provider_models_handler(httpd_req_t *req)
{
    ai_model_info_t models[AI_MAX_MODELS];
    int count = 0;

    // Check for provider query parameter
    size_t buf_len = httpd_req_get_url_query_len(req) + 1;
    if (buf_len > 1) {
        char *buf = malloc(buf_len);
        if (buf && httpd_req_get_url_query_str(req, buf, buf_len) == ESP_OK) {
            char param[8] = {0};
            if (httpd_query_key_value(buf, "provider", param, sizeof(param)) == ESP_OK) {
                int provider_type = atoi(param);
                count = chat_service_get_models_for_provider((ai_provider_type_t)provider_type, models, AI_MAX_MODELS);
            }
        }
        free(buf);
    }

    // If no provider param or failed, use current provider
    if (count <= 0) {
        count = chat_service_get_models(models, AI_MAX_MODELS);
    }

    cJSON *root = cJSON_CreateObject();
    cJSON *models_arr = cJSON_CreateArray();

    for (int i = 0; i < count && i < AI_MAX_MODELS; i++) {
        cJSON *model = cJSON_CreateObject();
        cJSON_AddStringToObject(model, "id", models[i].id);
        cJSON_AddStringToObject(model, "name", models[i].name);
        cJSON_AddItemToArray(models_arr, model);
    }

    cJSON_AddItemToObject(root, "models", models_arr);
    cJSON_AddNumberToObject(root, "count", count > 0 ? count : 0);

    char *resp_str = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);

    httpd_resp_set_type(req, "application/json");
    httpd_resp_sendstr(req, resp_str);
    free(resp_str);

    return ESP_OK;
}

// POST /api/provider/switch - Switch provider and/or model
static esp_err_t api_provider_switch_handler(httpd_req_t *req)
{
    char content[256] = {0};
    int received = httpd_req_recv(req, content, sizeof(content) - 1);
    if (received <= 0) {
        httpd_resp_set_type(req, "application/json");
        httpd_resp_sendstr(req, "{\"success\":false,\"error\":\"No data\"}");
        return ESP_OK;
    }

    cJSON *json = cJSON_Parse(content);
    if (!json) {
        httpd_resp_set_type(req, "application/json");
        httpd_resp_sendstr(req, "{\"success\":false,\"error\":\"Invalid JSON\"}");
        return ESP_OK;
    }

    cJSON *provider_id = cJSON_GetObjectItem(json, "provider");
    cJSON *model_id = cJSON_GetObjectItem(json, "model");

    if (!provider_id || !cJSON_IsNumber(provider_id)) {
        cJSON_Delete(json);
        httpd_resp_set_type(req, "application/json");
        httpd_resp_sendstr(req, "{\"success\":false,\"error\":\"Missing provider field\"}");
        return ESP_OK;
    }

    int id = provider_id->valueint;
    const char *model = (model_id && cJSON_IsString(model_id)) ? model_id->valuestring : NULL;

    // Validate provider ID
    if (id != AI_PROVIDER_QIANWEN && id != AI_PROVIDER_DEEPSEEK) {
        cJSON_Delete(json);
        httpd_resp_set_type(req, "application/json");
        httpd_resp_sendstr(req, "{\"success\":false,\"error\":\"Invalid provider ID\"}");
        return ESP_OK;
    }

    // Switch provider and model
    esp_err_t err = chat_service_switch_provider_and_model((ai_provider_type_t)id, model);
    cJSON_Delete(json);

    cJSON *resp = cJSON_CreateObject();
    if (err == ESP_OK) {
        cJSON_AddBoolToObject(resp, "success", true);
        cJSON_AddStringToObject(resp, "provider", chat_service_get_provider_name());
        cJSON_AddStringToObject(resp, "model", chat_service_get_current_model());
        ESP_LOGI(TAG, "Switched to: %s / %s", chat_service_get_provider_name(), chat_service_get_current_model());
    } else {
        cJSON_AddBoolToObject(resp, "success", false);
        cJSON_AddStringToObject(resp, "error", "Switch failed");
    }

    char *resp_str = cJSON_PrintUnformatted(resp);
    cJSON_Delete(resp);

    httpd_resp_set_type(req, "application/json");
    httpd_resp_sendstr(req, resp_str);
    free(resp_str);

    return ESP_OK;
}

void web_server_start(void)
{
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.stack_size = 8192;         // 增大栈空间
    config.max_uri_handlers = 20;     // URI处理器数量（增加到20）
    httpd_handle_t server = NULL;

    if (httpd_start(&server, &config) == ESP_OK) {
        // 主页（自动判断显示配网页或控制页）
        httpd_uri_t root = { .uri = "/", .method = HTTP_GET, .handler = root_handler };
        httpd_register_uri_handler(server, &root);

        // WiFi配网接口
        httpd_uri_t wifi_connect = { .uri = "/wifi_connect", .method = HTTP_GET, .handler = wifi_connect_handler };
        httpd_register_uri_handler(server, &wifi_connect);

        // 保存WiFi配置并重启（用于手机热点场景）
        httpd_uri_t wifi_save_reboot = { .uri = "/wifi_save_reboot", .method = HTTP_GET, .handler = wifi_save_reboot_handler };
        httpd_register_uri_handler(server, &wifi_save_reboot);

        // 清除WiFi配置
        httpd_uri_t wifi_clear = { .uri = "/wifi_clear", .method = HTTP_GET, .handler = wifi_clear_handler };
        httpd_register_uri_handler(server, &wifi_clear);

        // 天气信息
        httpd_uri_t info = { .uri = "/info", .method = HTTP_GET, .handler = info_handler };
        httpd_register_uri_handler(server, &info);

        // 系统信息API
        httpd_uri_t api_system = { .uri = "/api/system", .method = HTTP_GET, .handler = api_system_handler };
        httpd_register_uri_handler(server, &api_system);

        // 网络信息API
        httpd_uri_t api_network = { .uri = "/api/network", .method = HTTP_GET, .handler = api_network_handler };
        httpd_register_uri_handler(server, &api_network);

        // 断开WiFi API
        httpd_uri_t api_disconnect = { .uri = "/api/disconnect", .method = HTTP_GET, .handler = api_disconnect_handler };
        httpd_register_uri_handler(server, &api_disconnect);

        // ============ Chat API Endpoints ============

        // POST /api/chat - Send chat message
        httpd_uri_t api_chat = { .uri = "/api/chat", .method = HTTP_POST, .handler = api_chat_handler };
        httpd_register_uri_handler(server, &api_chat);

        // POST /api/apikey - Save API key
        httpd_uri_t api_apikey = { .uri = "/api/apikey", .method = HTTP_POST, .handler = api_apikey_handler };
        httpd_register_uri_handler(server, &api_apikey);

        // GET /api/apikey/status - Check API key status
        httpd_uri_t api_apikey_status = { .uri = "/api/apikey/status", .method = HTTP_GET, .handler = api_apikey_status_handler };
        httpd_register_uri_handler(server, &api_apikey_status);

        // POST /api/chat/clear - Clear chat history
        httpd_uri_t api_chat_clear = { .uri = "/api/chat/clear", .method = HTTP_POST, .handler = api_chat_clear_handler };
        httpd_register_uri_handler(server, &api_chat_clear);

        // GET /api/chat/history - Get chat history
        httpd_uri_t api_chat_history = { .uri = "/api/chat/history", .method = HTTP_GET, .handler = api_chat_history_handler };
        httpd_register_uri_handler(server, &api_chat_history);

        // ============ Provider API Endpoints ============

        // GET /api/provider/list - Get available providers
        httpd_uri_t api_provider_list = { .uri = "/api/provider/list", .method = HTTP_GET, .handler = api_provider_list_handler };
        httpd_register_uri_handler(server, &api_provider_list);

        // GET /api/provider/current - Get current provider and model
        httpd_uri_t api_provider_current = { .uri = "/api/provider/current", .method = HTTP_GET, .handler = api_provider_current_handler };
        httpd_register_uri_handler(server, &api_provider_current);

        // GET /api/provider/models - Get models for current provider
        httpd_uri_t api_provider_models = { .uri = "/api/provider/models", .method = HTTP_GET, .handler = api_provider_models_handler };
        httpd_register_uri_handler(server, &api_provider_models);

        // POST /api/provider/switch - Switch provider and model
        httpd_uri_t api_provider_switch = { .uri = "/api/provider/switch", .method = HTTP_POST, .handler = api_provider_switch_handler };
        httpd_register_uri_handler(server, &api_provider_switch);

        ESP_LOGI(TAG, "Web服务器启动成功! (含Chat API + Provider API + Model API)");
    } else {
        ESP_LOGE(TAG, "Web服务器启动失败!");
    }
}
