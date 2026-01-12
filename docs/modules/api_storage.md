# api_storage 模块

## 功能
API Key持久化存储，基于NVS（Non-Volatile Storage）。

## 支持的Key

| 名称 | 常量 | 说明 |
|------|------|------|
| qianwen | `API_KEY_QIANWEN` | 通义千问API Key |
| openai | `API_KEY_OPENAI` | OpenAI API Key |

## 接口

| 函数 | 说明 |
|------|------|
| `api_storage_init()` | 初始化存储 |
| `api_storage_save(key_name, key_value)` | 保存API Key |
| `api_storage_load(key_name)` | 读取API Key（需调用者释放内存） |
| `api_storage_delete(key_name)` | 删除API Key |
| `api_storage_exists(key_name)` | 检查API Key是否存在 |

## 使用示例

```c
api_storage_init();

// 保存
api_storage_save(API_KEY_QIANWEN, "sk-xxx");

// 读取
char *key = api_storage_load(API_KEY_QIANWEN);
if (key) {
    // 使用key
    free(key);
}

// 检查
if (api_storage_exists(API_KEY_OPENAI)) {
    // 已配置OpenAI
}
```

## 依赖
- nvs_flash
