/**
 * @file intent_handlers.h
 * @brief 意图处理器声明
 */

#ifndef INTENT_HANDLERS_H
#define INTENT_HANDLERS_H

#include "intent_dispatcher.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 时间查询处理器
 */
esp_err_t time_intent_handler(const intent_result_t *result, intent_response_t *response);

/**
 * @brief 天气查询处理器
 */
esp_err_t weather_intent_handler(const intent_result_t *result, intent_response_t *response);

/**
 * @brief 音量控制处理器
 */
esp_err_t volume_intent_handler(const intent_result_t *result, intent_response_t *response);

/**
 * @brief 系统信息处理器
 */
esp_err_t system_intent_handler(const intent_result_t *result, intent_response_t *response);

#ifdef __cplusplus
}
#endif

#endif // INTENT_HANDLERS_H
