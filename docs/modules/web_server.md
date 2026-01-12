# web_server 模块

## 功能
HTTP Web服务器，提供配网页面、控制页面和REST API。

## 接口

| 函数 | 说明 |
|------|------|
| `web_server_start()` | 启动Web服务器 |

## API端点

### 页面

| 路径 | 方法 | 说明 |
|------|------|------|
| `/` | GET | 主页（AP模式显示配网页，STA模式显示控制页） |

### WiFi配网

| 路径 | 方法 | 说明 |
|------|------|------|
| `/wifi_connect` | GET | 连接WiFi（参数: ssid, pass） |
| `/wifi_save_reboot` | GET | 保存配置并重启 |
| `/wifi_clear` | GET | 清除WiFi配置 |

### 系统信息

| 路径 | 方法 | 说明 |
|------|------|------|
| `/api/system` | GET | 系统信息（芯片、内存、运行时间） |
| `/api/network` | GET | 网络信息（SSID、IP、RSSI） |
| `/api/disconnect` | GET | 断开WiFi切换到AP模式 |

### 聊天功能

| 路径 | 方法 | 说明 |
|------|------|------|
| `/api/chat` | POST | 发送聊天消息 |
| `/api/chat/clear` | POST | 清空聊天历史 |
| `/api/chat/history` | GET | 获取聊天历史 |
| `/api/apikey` | POST | 保存API Key |
| `/api/apikey/status` | GET | 检查API Key状态 |

### AI提供者

| 路径 | 方法 | 说明 |
|------|------|------|
| `/api/provider/list` | GET | 获取提供者列表 |
| `/api/provider/current` | GET | 获取当前提供者和模型 |
| `/api/provider/models` | GET | 获取模型列表（参数: provider） |
| `/api/provider/switch` | POST | 切换提供者和模型 |

### 天气

| 路径 | 方法 | 说明 |
|------|------|------|
| `/info` | GET | 获取天气信息（参数: city） |

## API示例

```bash
# 发送聊天消息
curl -X POST http://192.168.1.100/api/chat \
  -H "Content-Type: application/json" \
  -d '{"message":"你好"}'

# 切换AI提供者
curl -X POST http://192.168.1.100/api/provider/switch \
  -H "Content-Type: application/json" \
  -d '{"provider":2,"model":"deepseek-chat"}'
```

## 依赖
- esp_http_server
- chat
- wifi_manager
- display
