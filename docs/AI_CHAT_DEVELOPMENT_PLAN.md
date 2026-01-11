# ESP32 AI对话系统 - 开发计划

## 一、项目概述

### 1.1 项目目标
- 第一阶段：Web文字聊天 → AI回复 → OLED显示
- 第二阶段：语音输入 → AI回复 → 语音播放 + OLED显示

### 1.2 设计原则
- **低耦合**：AI服务抽象化，可随时切换不同AI模型
- **可扩展**：预留语音输入/输出接口
- **模块化**：各功能独立，便于维护和测试

---

## 二、系统架构

### 2.1 整体架构图

```
┌─────────────────────────────────────────────────────────────────┐
│                          应用层                                  │
│  ┌─────────────┐  ┌─────────────┐  ┌─────────────┐             │
│  │  Web Chat   │  │ Voice Chat  │  │   Display   │             │
│  │  (文字聊天)  │  │ (语音聊天)  │  │  (显示输出)  │             │
│  └──────┬──────┘  └──────┬──────┘  └──────┬──────┘             │
│         │                │                │                     │
├─────────┴────────────────┴────────────────┴─────────────────────┤
│                          服务层                                  │
│  ┌──────────────────────────────────────────────────────────┐  │
│  │                    Chat Service                           │  │
│  │              (对话管理、历史记录、上下文)                    │  │
│  └─────────────────────────┬────────────────────────────────┘  │
│                            │                                    │
├────────────────────────────┴────────────────────────────────────┤
│                         抽象接口层                               │
│  ┌──────────────────────────────────────────────────────────┐  │
│  │                  AI Provider Interface                    │  │
│  │     (统一接口，屏蔽不同AI模型的差异)                         │  │
│  │                                                          │  │
│  │   ai_provider_t:                                         │  │
│  │   - init()                                               │  │
│  │   - chat(message) -> response                            │  │
│  │   - destroy()                                            │  │
│  └─────────────────────────┬────────────────────────────────┘  │
│                            │                                    │
├────────────────────────────┴────────────────────────────────────┤
│                          实现层                                  │
│  ┌────────────┐  ┌────────────┐  ┌────────────┐               │
│  │  Qwen      │  │  Wenxin    │  │  Spark     │  ...更多      │
│  │ (通义千问)  │  │ (文心一言)  │  │ (讯飞星火)  │               │
│  └────────────┘  └────────────┘  └────────────┘               │
│                                                                 │
└─────────────────────────────────────────────────────────────────┘
```

### 2.2 目录结构

```
components/
├── ai_chat/                    # AI对话核心组件
│   ├── include/
│   │   ├── ai_provider.h       # AI提供者抽象接口
│   │   ├── ai_qwen.h           # 通义千问实现
│   │   ├── ai_wenxin.h         # 文心一言实现（预留）
│   │   ├── chat_service.h      # 对话服务
│   │   └── chat_config.h       # 配置管理（API Key等）
│   ├── ai_provider.c           # 接口实现
│   ├── ai_qwen.c               # 通义千问实现
│   ├── chat_service.c          # 对话服务实现
│   ├── chat_config.c           # 配置管理实现
│   └── CMakeLists.txt
│
├── audio/                      # 音频组件（第二阶段）
│   ├── include/
│   │   ├── audio_input.h       # 音频输入抽象
│   │   ├── audio_output.h      # 音频输出抽象
│   │   ├── speech_to_text.h    # 语音识别抽象
│   │   └── text_to_speech.h    # 语音合成抽象
│   └── ...
│
└── (现有组件)
    ├── wifi_manager/
    ├── display/
    ├── web_server/
    └── services/
```

---

## 三、API Key 管理

### 3.1 获取通义千问 API Key

**步骤：**

1. 访问 [阿里云DashScope](https://dashscope.console.aliyun.com/)
2. 注册/登录阿里云账号
3. 开通 DashScope 服务
4. 进入「API-KEY管理」
5. 点击「创建新的API-KEY」
6. 复制保存 API Key（格式：`sk-xxxxxxxxxxxxxxxx`）

### 3.2 API Key 存储方案

**方案对比：**

| 方案 | 安全性 | 灵活性 | 推荐场景 |
|------|--------|--------|---------|
| 代码硬编码 | ❌ 低 | ❌ 低 | 不推荐 |
| NVS存储 | ✅ 中 | ✅ 高 | **推荐** |
| SD卡配置文件 | ✅ 中 | ✅ 高 | 有SD卡时 |
| Web配置 | ✅ 中 | ✅ 高 | 用户友好 |

**采用方案：NVS存储 + Web配置界面**

```c
// 存储结构
NVS Namespace: "ai_config"
├── "api_key"      : string  // API Key
├── "provider"     : string  // 当前使用的AI提供者 ("qwen", "wenxin", "spark")
├── "model"        : string  // 模型名称 ("qwen-turbo", "qwen-plus")
└── "max_tokens"   : int     // 最大回复长度
```

### 3.3 配置流程

```
首次使用：
1. ESP32启动 → 检测无API Key
2. Web界面显示配置页面
3. 用户输入API Key
4. 保存到NVS
5. 开始使用

后续使用：
1. ESP32启动 → 从NVS读取API Key
2. 直接可用

切换AI模型：
1. Web设置页面选择新模型
2. 输入对应的API Key
3. 保存并切换
```

---

## 四、接口设计

### 4.1 AI Provider 抽象接口

```c
// ai_provider.h

// AI提供者类型
typedef enum {
    AI_PROVIDER_QWEN,       // 通义千问
    AI_PROVIDER_WENXIN,     // 文心一言
    AI_PROVIDER_SPARK,      // 讯飞星火
    AI_PROVIDER_CUSTOM,     // 自定义
} ai_provider_type_t;

// 聊天消息
typedef struct {
    const char *role;       // "user" 或 "assistant"
    const char *content;    // 消息内容
} chat_message_t;

// 聊天响应
typedef struct {
    char *content;          // 回复内容（需要free）
    int tokens_used;        // 消耗的tokens
    int error_code;         // 错误码（0=成功）
    char *error_msg;        // 错误信息
} chat_response_t;

// AI提供者接口
typedef struct ai_provider {
    ai_provider_type_t type;

    // 初始化
    int (*init)(struct ai_provider *self, const char *api_key);

    // 发送聊天请求
    chat_response_t* (*chat)(struct ai_provider *self,
                             chat_message_t *messages,
                             int message_count);

    // 释放响应
    void (*free_response)(chat_response_t *response);

    // 销毁
    void (*destroy)(struct ai_provider *self);

    // 私有数据
    void *private_data;
} ai_provider_t;

// 创建AI提供者
ai_provider_t* ai_provider_create(ai_provider_type_t type);

// 销毁AI提供者
void ai_provider_destroy(ai_provider_t *provider);
```

### 4.2 Chat Service 接口

```c
// chat_service.h

// 对话配置
typedef struct {
    int max_history;        // 最大历史记录数
    int max_response_len;   // 最大回复长度
    const char *system_prompt;  // 系统提示词
} chat_config_t;

// 初始化对话服务
int chat_service_init(chat_config_t *config);

// 发送消息并获取回复
// 输入来源可以是文字或语音转文字
char* chat_service_send(const char *user_message);

// 清空对话历史
void chat_service_clear_history(void);

// 获取对话历史
chat_message_t* chat_service_get_history(int *count);

// 设置AI提供者
int chat_service_set_provider(ai_provider_type_t type, const char *api_key);

// 销毁对话服务
void chat_service_destroy(void);
```

### 4.3 输入/输出抽象（为语音预留）

```c
// chat_input.h - 输入抽象

typedef enum {
    INPUT_TYPE_TEXT,        // 文字输入（Web）
    INPUT_TYPE_VOICE,       // 语音输入（麦克风）
} input_type_t;

typedef struct {
    input_type_t type;
    char *text;             // 转换后的文字
} chat_input_t;

// chat_output.h - 输出抽象

typedef enum {
    OUTPUT_TYPE_DISPLAY,    // OLED显示
    OUTPUT_TYPE_VOICE,      // 语音播放
    OUTPUT_TYPE_WEB,        // Web页面
} output_type_t;

// 输出回复
void chat_output(const char *text, output_type_t type);

// 同时输出到多个目标
void chat_output_multi(const char *text, output_type_t *types, int count);
```

---

## 五、开发任务清单

### 第一阶段：文字聊天（当前）

| 序号 | 任务 | 文件 | 状态 | 优先级 |
|------|------|------|------|--------|
| 1.1 | 创建 ai_chat 组件目录结构 | components/ai_chat/ | 待开发 | P0 |
| 1.2 | 实现 chat_config 配置管理 | chat_config.c/h | 待开发 | P0 |
| 1.3 | 实现 ai_provider 抽象接口 | ai_provider.c/h | 待开发 | P0 |
| 1.4 | 实现 ai_qwen 通义千问 | ai_qwen.c/h | 待开发 | P0 |
| 1.5 | 实现 chat_service 对话服务 | chat_service.c/h | 待开发 | P0 |
| 1.6 | Web聊天页面 | web_server.c | 待开发 | P0 |
| 1.7 | Web配置页面（API Key） | web_server.c | 待开发 | P1 |
| 1.8 | OLED显示优化（长文本） | display.c | 待开发 | P1 |
| 1.9 | 对话历史管理 | chat_service.c | 待开发 | P2 |
| 1.10 | 错误处理和重试机制 | ai_qwen.c | 待开发 | P2 |

### 第二阶段：语音聊天（设备到货后）

| 序号 | 任务 | 文件 | 状态 | 优先级 |
|------|------|------|------|--------|
| 2.1 | 创建 audio 组件 | components/audio/ | 待开发 | P0 |
| 2.2 | I2S麦克风驱动 | audio_input.c | 待开发 | P0 |
| 2.3 | I2S功放驱动 | audio_output.c | 待开发 | P0 |
| 2.4 | 语音识别集成 | speech_to_text.c | 待开发 | P0 |
| 2.5 | 语音合成集成 | text_to_speech.c | 待开发 | P0 |
| 2.6 | 唤醒词检测 | wake_word.c | 待开发 | P1 |
| 2.7 | 语音聊天主流程 | voice_chat.c | 待开发 | P0 |

---

## 六、通义千问 API 详解

### 6.1 API 信息

| 项目 | 值 |
|------|-----|
| 接口地址 | `https://dashscope.aliyuncs.com/api/v1/services/aigc/text-generation/generation` |
| 请求方式 | POST |
| 认证方式 | Bearer Token (API Key) |
| 数据格式 | JSON |

### 6.2 请求格式

```json
{
    "model": "qwen-turbo",
    "input": {
        "messages": [
            {
                "role": "system",
                "content": "你是一个友好的AI助手，请用简洁的中文回复。"
            },
            {
                "role": "user",
                "content": "你好"
            }
        ]
    },
    "parameters": {
        "max_tokens": 150,
        "temperature": 0.7
    }
}
```

### 6.3 响应格式

```json
{
    "output": {
        "text": "你好！很高兴见到你，有什么我可以帮助你的吗？",
        "finish_reason": "stop"
    },
    "usage": {
        "input_tokens": 25,
        "output_tokens": 18,
        "total_tokens": 43
    },
    "request_id": "xxx"
}
```

### 6.4 模型选择

| 模型 | 特点 | 价格 | 推荐场景 |
|------|------|------|---------|
| qwen-turbo | 速度快 | 最便宜 | **日常聊天（推荐）** |
| qwen-plus | 效果好 | 中等 | 复杂对话 |
| qwen-max | 最强 | 最贵 | 专业场景 |

### 6.5 ESP32 调用示例

```c
// 简化示例
esp_http_client_config_t config = {
    .url = "https://dashscope.aliyuncs.com/api/v1/services/aigc/text-generation/generation",
    .method = HTTP_METHOD_POST,
    .transport_type = HTTP_TRANSPORT_OVER_SSL,
    .crt_bundle_attach = esp_crt_bundle_attach,  // 使用内置证书
};

esp_http_client_handle_t client = esp_http_client_init(&config);

// 设置请求头
esp_http_client_set_header(client, "Authorization", "Bearer sk-xxxxx");
esp_http_client_set_header(client, "Content-Type", "application/json");

// 设置请求体
esp_http_client_set_post_field(client, json_body, strlen(json_body));

// 执行请求
esp_http_client_perform(client);
```

---

## 七、Web界面设计

### 7.1 聊天页面

```
┌─────────────────────────────────────────┐
│  🤖 ESP32 AI Chat                       │
├─────────────────────────────────────────┤
│                                         │
│  ┌─────────────────────────────────┐   │
│  │ AI: 你好！有什么可以帮你的？      │   │
│  └─────────────────────────────────┘   │
│                                         │
│  ┌─────────────────────────────────┐   │
│  │ 你: 我今天好累啊                  │   │
│  └─────────────────────────────────┘   │
│                                         │
│  ┌─────────────────────────────────┐   │
│  │ AI: 辛苦了！工作太忙了吗？        │   │
│  │     回家好好休息一下吧~           │   │
│  └─────────────────────────────────┘   │
│                                         │
├─────────────────────────────────────────┤
│  ┌─────────────────────────┐  ┌─────┐ │
│  │ 输入消息...              │  │ 发送 │ │
│  └─────────────────────────┘  └─────┘ │
└─────────────────────────────────────────┘
```

### 7.2 设置页面（Settings Tab）

```
┌─────────────────────────────────────────┐
│  ⚙️ AI Settings                         │
├─────────────────────────────────────────┤
│                                         │
│  AI Provider:                           │
│  ┌─────────────────────────────────┐   │
│  │ [✓] 通义千问  [ ] 文心  [ ] 讯飞  │   │
│  └─────────────────────────────────┘   │
│                                         │
│  API Key:                               │
│  ┌─────────────────────────────────┐   │
│  │ sk-xxxxxxxxxxxx                  │   │
│  └─────────────────────────────────┘   │
│                                         │
│  Model:                                 │
│  ┌─────────────────────────────────┐   │
│  │ qwen-turbo              ▼       │   │
│  └─────────────────────────────────┘   │
│                                         │
│  ┌─────────────────────────────────┐   │
│  │           保存设置               │   │
│  └─────────────────────────────────┘   │
│                                         │
└─────────────────────────────────────────┘
```

---

## 八、OLED显示方案

### 8.1 显示限制

| 参数 | 值 |
|------|-----|
| 屏幕尺寸 | 128 x 64 像素 |
| 字体大小 | 12px（最小） |
| 每行字符 | 约10个汉字 |
| 显示行数 | 约4-5行 |

### 8.2 长文本处理

```
方案1：截断显示
- 只显示前N个字符
- 末尾显示"..."

方案2：滚动显示
- 自动向上滚动
- 每2秒滚动一行

方案3：分页显示（推荐）
- 按页显示
- 自动翻页或手动翻页
```

### 8.3 显示格式

```
┌────────────────────┐
│ 📱 192.168.1.100   │  <- 状态栏（IP）
├────────────────────┤
│ Q: 今天天气怎样     │  <- 问题（简短）
│                    │
│ A: 我无法获取实    │  <- 回答
│ 时天气，建议查看   │
│ 天气APP...        │
└────────────────────┘
```

---

## 九、错误处理

### 9.1 错误类型

| 错误码 | 说明 | 处理方式 |
|--------|------|---------|
| -1 | 网络连接失败 | 显示"网络错误"，提示检查WiFi |
| -2 | API Key无效 | 显示"请配置API Key" |
| -3 | 请求超时 | 重试1次，失败则提示 |
| -4 | 余额不足 | 显示"API余额不足" |
| -5 | 服务器错误 | 显示"服务暂不可用" |

### 9.2 重试机制

```c
#define MAX_RETRY 2
#define RETRY_DELAY_MS 1000

for (int i = 0; i < MAX_RETRY; i++) {
    response = ai_chat_request(message);
    if (response->error_code == 0) {
        break;  // 成功
    }
    vTaskDelay(pdMS_TO_TICKS(RETRY_DELAY_MS));
}
```

---

## 十、后续扩展

### 10.1 切换AI模型

只需实现新的 `ai_provider_t` 接口：

```c
// 添加新模型（如文心一言）
ai_provider_t* ai_wenxin_create(void);

// 使用时切换
chat_service_set_provider(AI_PROVIDER_WENXIN, "your-api-key");
```

### 10.2 添加语音功能

```c
// 语音输入 -> 文字 -> AI -> 文字 -> 语音输出

// 1. 录音
audio_record_start();
// 2. 语音识别
char *text = speech_to_text(audio_data);
// 3. AI对话（复用现有接口）
char *response = chat_service_send(text);
// 4. 语音合成播放
text_to_speech_play(response);
// 5. OLED显示
display_chat(text, response);
```

---

## 十一、开发顺序

```
Week 1: 基础框架
├── 1. 创建 ai_chat 组件结构
├── 2. 实现配置管理（NVS存储API Key）
└── 3. 实现 ai_provider 抽象接口

Week 2: 核心功能
├── 4. 实现通义千问调用
├── 5. 实现 chat_service
└── 6. Web聊天页面

Week 3: 完善优化
├── 7. OLED显示优化
├── 8. 错误处理
└── 9. 测试调试

后续: 语音功能
├── 10. 等待硬件到货
├── 11. 实现音频驱动
└── 12. 集成语音识别/合成
```

---

## 十二、注意事项

1. **API Key安全**：不要将API Key提交到Git
2. **内存管理**：AI响应需要及时释放
3. **超时处理**：设置合理的HTTP超时时间（10-30秒）
4. **中文编码**：确保UTF-8编码正确处理
5. **HTTPS证书**：使用ESP-IDF内置证书包

---

*文档版本: v1.0*
*创建日期: 2024-01-02*
*作者: Claude AI Assistant*
