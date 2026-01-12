# ai_providers 模块

## 功能
AI服务提供者抽象层，支持多种AI服务（通义千问、DeepSeek等）的统一接口。

## 支持的提供者
| 类型 | 枚举值 | 说明 |
|------|--------|------|
| AI_PROVIDER_QIANWEN | 0 | 阿里通义千问 |
| AI_PROVIDER_DEEPSEEK | 2 | DeepSeek |
| AI_PROVIDER_OPENAI | 1 | OpenAI（预留） |

## 数据结构

```c
// 配置
typedef struct {
    const char *api_key;        // API密钥
    const char *model;          // 模型名称
    const char *system_prompt;  // 系统提示词
    int timeout_ms;             // 超时时间
    int max_tokens;             // 最大token数
} ai_config_t;

// 消息（对话历史用）
typedef struct {
    char role[16];              // "user" 或 "assistant"
    char content[1024];         // 消息内容
} ai_message_t;

// 模型信息
typedef struct {
    char id[32];                // 模型ID
    char name[48];              // 显示名称
} ai_model_info_t;
```

## 接口

| 函数 | 说明 |
|------|------|
| `ai_provider_create(type)` | 创建提供者实例 |
| `ai_provider_init(provider, config)` | 初始化提供者 |
| `ai_provider_chat(provider, input, output, size)` | 单轮对话 |
| `ai_provider_chat_with_history(provider, history, count, input, output, size)` | 多轮对话 |
| `ai_provider_get_models(provider, models, max)` | 获取可用模型列表 |
| `ai_provider_set_model(provider, model_id)` | 设置当前模型 |
| `ai_provider_get_current_model(provider)` | 获取当前模型ID |
| `ai_provider_get_name(provider)` | 获取提供者名称 |
| `ai_provider_is_ready(provider)` | 检查是否就绪 |
| `ai_provider_destroy(provider)` | 销毁实例 |
| `ai_provider_get_default_config(type)` | 获取默认配置 |

## 使用示例

```c
// 创建并初始化
ai_provider_t *provider = ai_provider_create(AI_PROVIDER_DEEPSEEK);
ai_config_t config = ai_provider_get_default_config(AI_PROVIDER_DEEPSEEK);
ai_provider_init(provider, &config);

// 对话
char response[1024];
ai_provider_chat(provider, "你好", response, sizeof(response));

// 销毁
ai_provider_destroy(provider);
```

## 依赖
- esp_http_client
- cJSON
