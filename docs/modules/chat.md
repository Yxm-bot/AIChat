# chat 模块

## 功能
聊天服务层，整合AI提供者、对话历史管理、OLED显示输出。

## 数据结构

```c
// 配置
typedef struct {
    ai_provider_type_t ai_type;  // AI提供者类型
    const char *system_prompt;   // 系统提示词
    int max_history;             // 最大历史记录数（0-10）
    bool auto_display;           // 自动显示到OLED
} chat_config_t;

// 响应
typedef struct {
    char full_response[1024];    // 完整回复
    char oled_text[68];          // OLED格式化文本
    bool success;                // 是否成功
    int tokens_used;             // 使用的token数
} chat_response_t;
```

## 接口

| 函数 | 说明 |
|------|------|
| `chat_service_init(config)` | 初始化服务 |
| `chat_service_deinit()` | 反初始化 |
| `chat_service_is_ready()` | 检查是否就绪 |
| `chat_service_send(input, response)` | 发送消息并获取回复 |
| `chat_service_send_simple(input)` | 简化发送（自动显示） |
| `chat_service_clear_history()` | 清空对话历史 |
| `chat_service_get_history_count()` | 获取历史记录数 |
| `chat_service_get_history_json(buf, size)` | 导出历史为JSON |
| `chat_service_set_api_key(key)` | 设置API密钥 |
| `chat_service_has_api_key()` | 检查是否有密钥 |
| `chat_service_display_on_oled(text)` | 在OLED显示文本 |
| `chat_service_switch_provider(type)` | 切换AI提供者 |
| `chat_service_get_current_provider()` | 获取当前提供者 |
| `chat_service_get_provider_name()` | 获取提供者名称 |
| `chat_service_get_models(models, max)` | 获取模型列表 |
| `chat_service_set_model(model_id)` | 设置模型 |
| `chat_service_get_current_model()` | 获取当前模型 |
| `chat_service_get_default_config()` | 获取默认配置 |

## 使用示例

```c
// 初始化
chat_config_t cfg = chat_service_get_default_config();
cfg.max_history = 10;
cfg.auto_display = true;
chat_service_init(&cfg);

// 发送消息
chat_response_t resp;
chat_service_send("今天天气怎么样", &resp);
printf("AI: %s\n", resp.full_response);

// 切换模型
chat_service_switch_provider(AI_PROVIDER_QIANWEN);
chat_service_set_model("qwen-max");
```

## 依赖
- ai_providers
- display
- api_storage
