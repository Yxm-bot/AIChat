/**
 * @file intent_rules.c
 * @brief 意图识别规则表 - 关键词匹配规则
 *
 * 规则匹配策略：
 * 1. 按优先级从高到低匹配
 * 2. 支持多关键词组合匹配
 * 3. 支持提取数字参数
 */

#include "intent_dispatcher.h"
#include <string.h>
#include <stdlib.h>
#include <ctype.h>

/**
 * @brief 意图规则结构
 */
typedef struct {
    const char *keyword;        // 主关键词
    const char *keyword2;       // 辅助关键词（可选，NULL表示不需要）
    intent_type_t type;         // 意图类型
    const char *action;         // 动作标识
    int priority;               // 优先级（数值越大优先级越高）
} intent_rule_t;

/**
 * @brief 规则表（按优先级排序）
 *
 * 规则设计原则：
 * 1. 具体词优先于模糊词
 * 2. 多关键词组合优先于单关键词
 * 3. 常用表达覆盖全面
 */
static const intent_rule_t s_rules[] = {
    // ===== 时间查询（优先级 100）=====
    {"现在几点",   NULL,   INTENT_TIME_QUERY,    "time",     100},
    {"几点了",     NULL,   INTENT_TIME_QUERY,    "time",     100},
    {"几点钟",     NULL,   INTENT_TIME_QUERY,    "time",     100},
    {"什么时间",   NULL,   INTENT_TIME_QUERY,    "time",     99},
    {"报时",       NULL,   INTENT_TIME_QUERY,    "time",     99},
    {"几点",       NULL,   INTENT_TIME_QUERY,    "time",     90},
    {"时间",       NULL,   INTENT_TIME_QUERY,    "time",     80},

    {"今天几号",   NULL,   INTENT_TIME_QUERY,    "date",     100},
    {"几月几号",   NULL,   INTENT_TIME_QUERY,    "date",     100},
    {"什么日期",   NULL,   INTENT_TIME_QUERY,    "date",     99},
    {"今天日期",   NULL,   INTENT_TIME_QUERY,    "date",     99},
    {"几号",       NULL,   INTENT_TIME_QUERY,    "date",     90},
    {"日期",       NULL,   INTENT_TIME_QUERY,    "date",     80},

    {"今天星期几", NULL,   INTENT_TIME_QUERY,    "weekday",  100},
    {"今天周几",   NULL,   INTENT_TIME_QUERY,    "weekday",  100},
    {"星期几",     NULL,   INTENT_TIME_QUERY,    "weekday",  90},
    {"周几",       NULL,   INTENT_TIME_QUERY,    "weekday",  90},

    // ===== 天气查询（优先级 100）=====
    {"天气怎么样", NULL,   INTENT_WEATHER_QUERY, "full",     100},
    {"天气如何",   NULL,   INTENT_WEATHER_QUERY, "full",     100},
    {"今天天气",   NULL,   INTENT_WEATHER_QUERY, "full",     100},
    {"查天气",     NULL,   INTENT_WEATHER_QUERY, "full",     99},
    {"天气",       NULL,   INTENT_WEATHER_QUERY, "full",     80},

    {"现在多少度", NULL,   INTENT_WEATHER_QUERY, "temp",     100},
    {"气温多少",   NULL,   INTENT_WEATHER_QUERY, "temp",     100},
    {"多少度",     NULL,   INTENT_WEATHER_QUERY, "temp",     90},
    {"温度",       NULL,   INTENT_WEATHER_QUERY, "temp",     80},

    {"会下雨吗",   NULL,   INTENT_WEATHER_QUERY, "rain",     100},
    {"下雨",       NULL,   INTENT_WEATHER_QUERY, "rain",     80},
    {"湿度",       NULL,   INTENT_WEATHER_QUERY, "humidity", 80},

    // ===== 音量控制（优先级 100）=====
    {"音量大一点", NULL,   INTENT_VOLUME_CTRL,   "up",       100},
    {"声音大一点", NULL,   INTENT_VOLUME_CTRL,   "up",       100},
    {"音量调大",   NULL,   INTENT_VOLUME_CTRL,   "up",       100},
    {"大声一点",   NULL,   INTENT_VOLUME_CTRL,   "up",       99},
    {"大点声",     NULL,   INTENT_VOLUME_CTRL,   "up",       99},
    {"音量大",     NULL,   INTENT_VOLUME_CTRL,   "up",       90},
    {"声音大",     NULL,   INTENT_VOLUME_CTRL,   "up",       90},

    {"音量小一点", NULL,   INTENT_VOLUME_CTRL,   "down",     100},
    {"声音小一点", NULL,   INTENT_VOLUME_CTRL,   "down",     100},
    {"音量调小",   NULL,   INTENT_VOLUME_CTRL,   "down",     100},
    {"小声一点",   NULL,   INTENT_VOLUME_CTRL,   "down",     99},
    {"小点声",     NULL,   INTENT_VOLUME_CTRL,   "down",     99},
    {"音量小",     NULL,   INTENT_VOLUME_CTRL,   "down",     90},
    {"声音小",     NULL,   INTENT_VOLUME_CTRL,   "down",     90},

    {"音量最大",   NULL,   INTENT_VOLUME_CTRL,   "max",      100},
    {"声音最大",   NULL,   INTENT_VOLUME_CTRL,   "max",      100},
    {"音量最小",   NULL,   INTENT_VOLUME_CTRL,   "min",      100},
    {"声音最小",   NULL,   INTENT_VOLUME_CTRL,   "min",      100},

    {"静音",       NULL,   INTENT_VOLUME_CTRL,   "mute",     100},
    {"关闭声音",   NULL,   INTENT_VOLUME_CTRL,   "mute",     100},
    {"取消静音",   NULL,   INTENT_VOLUME_CTRL,   "unmute",   100},
    {"恢复声音",   NULL,   INTENT_VOLUME_CTRL,   "unmute",   100},
    {"打开声音",   NULL,   INTENT_VOLUME_CTRL,   "unmute",   100},
    {"开启声音",   NULL,   INTENT_VOLUME_CTRL,   "unmute",   100},
    {"声音打开",   NULL,   INTENT_VOLUME_CTRL,   "unmute",   100},
    {"开声音",     NULL,   INTENT_VOLUME_CTRL,   "unmute",   99},

    {"音量调到",   NULL,   INTENT_VOLUME_CTRL,   "set",      95},  // 需要提取数字
    {"音量设为",   NULL,   INTENT_VOLUME_CTRL,   "set",      95},
    {"音量设置",   NULL,   INTENT_VOLUME_CTRL,   "set",      95},

    // ===== 聊天模式控制（优先级 110，最高）=====
    {"开始聊天",   NULL,   INTENT_CHAT_MODE,     "enter",    110},
    {"进入聊天",   NULL,   INTENT_CHAT_MODE,     "enter",    110},
    {"我想聊天",   NULL,   INTENT_CHAT_MODE,     "enter",    110},
    {"开启聊天",   NULL,   INTENT_CHAT_MODE,     "enter",    110},
    {"聊天模式",   NULL,   INTENT_CHAT_MODE,     "enter",    110},
    {"和你聊天",   NULL,   INTENT_CHAT_MODE,     "enter",    110},
    {"跟你聊天",   NULL,   INTENT_CHAT_MODE,     "enter",    110},

    {"结束聊天",   NULL,   INTENT_CHAT_MODE,     "exit",     110},
    {"退出聊天",   NULL,   INTENT_CHAT_MODE,     "exit",     110},
    {"关闭聊天",   NULL,   INTENT_CHAT_MODE,     "exit",     110},
    {"不聊了",     NULL,   INTENT_CHAT_MODE,     "exit",     110},
    {"停止聊天",   NULL,   INTENT_CHAT_MODE,     "exit",     110},

    // ===== 系统信息（优先级 90）=====
    {"WiFi状态",   NULL,   INTENT_SYSTEM_INFO,   "wifi",     100},
    {"网络状态",   NULL,   INTENT_SYSTEM_INFO,   "wifi",     100},
    {"网络怎么样", NULL,   INTENT_SYSTEM_INFO,   "wifi",     99},
    {"联网了吗",   NULL,   INTENT_SYSTEM_INFO,   "wifi",     99},

    {"IP地址",     NULL,   INTENT_SYSTEM_INFO,   "ip",       100},
    {"设备地址",   NULL,   INTENT_SYSTEM_INFO,   "ip",       99},

    {"设备状态",   NULL,   INTENT_SYSTEM_INFO,   "status",   100},
    {"系统状态",   NULL,   INTENT_SYSTEM_INFO,   "status",   100},
    {"运行状态",   NULL,   INTENT_SYSTEM_INFO,   "status",   99},

    // 结束标记
    {NULL, NULL, INTENT_UNKNOWN, NULL, 0}
};

/**
 * @brief 从文本中提取数字
 * @param text 输入文本
 * @return 提取的数字，未找到返回-1
 */
static int extract_number(const char *text)
{
    if (!text) return -1;

    const char *p = text;
    while (*p) {
        if (isdigit((unsigned char)*p)) {
            return atoi(p);
        }
        // 处理中文数字（简单支持）
        if (strncmp(p, "一", 3) == 0) return 1;
        if (strncmp(p, "二", 3) == 0) return 2;
        if (strncmp(p, "三", 3) == 0) return 3;
        if (strncmp(p, "四", 3) == 0) return 4;
        if (strncmp(p, "五", 3) == 0) return 5;
        if (strncmp(p, "六", 3) == 0) return 6;
        if (strncmp(p, "七", 3) == 0) return 7;
        if (strncmp(p, "八", 3) == 0) return 8;
        if (strncmp(p, "九", 3) == 0) return 9;
        if (strncmp(p, "十", 3) == 0) {
            // 处理"十"、"十五"、"二十"等
            const char *next = p + 3;
            if (*next == '\0' || !isdigit((unsigned char)*next)) {
                // 检查前面有没有数字（如"二十"）
                return 10;
            }
        }
        p++;
    }
    return -1;
}

/**
 * @brief 根据规则表匹配意图
 * @param text 输入文本
 * @return 匹配结果
 */
intent_result_t intent_rules_match(const char *text)
{
    intent_result_t result = {0};
    result.type = INTENT_UNKNOWN;
    result.confidence = 0;

    if (!text || strlen(text) == 0) {
        return result;
    }

    int best_priority = -1;
    const intent_rule_t *best_rule = NULL;

    // 遍历规则表
    for (const intent_rule_t *rule = s_rules; rule->keyword != NULL; rule++) {
        // 检查主关键词
        if (strstr(text, rule->keyword) == NULL) {
            continue;
        }

        // 检查辅助关键词（如果有）
        if (rule->keyword2 != NULL && strstr(text, rule->keyword2) == NULL) {
            continue;
        }

        // 选择优先级最高的规则
        if (rule->priority > best_priority) {
            best_priority = rule->priority;
            best_rule = rule;
        }
    }

    // 填充结果
    if (best_rule != NULL) {
        result.type = best_rule->type;
        strncpy(result.action, best_rule->action, sizeof(result.action) - 1);
        result.confidence = best_priority;

        // 提取数字参数（用于音量设置等）
        if (strcmp(best_rule->action, "set") == 0) {
            result.param_int = extract_number(text);
        }
    }

    return result;
}

/**
 * @brief 获取规则表（供调试使用）
 */
const void* intent_rules_get_table(void)
{
    return s_rules;
}
