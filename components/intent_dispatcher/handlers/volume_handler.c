/**
 * @file volume_handler.c
 * @brief 音量控制意图处理器
 *
 * 复用 audio_player 模块，提供音量调节功能
 */

#include "intent_handlers.h"
#include "audio_player.h"
#include "esp_log.h"
#include <string.h>

static const char *TAG = "VOLUME_HANDLER";

// 音量调节步长
#define VOLUME_STEP  20

// 保存静音前的音量
static uint8_t s_volume_before_mute = 50;

/**
 * @brief 音量控制意图处理器
 */
esp_err_t volume_intent_handler(const intent_result_t *result, intent_response_t *response)
{
    if (!result || !response) {
        return ESP_ERR_INVALID_ARG;
    }

    response->handled = true;
    response->success = true;

    uint8_t current_vol = audio_player_get_volume();
    uint8_t new_vol = current_vol;

    if (strcmp(result->action, "up") == 0) {
        // 音量增大
        new_vol = (current_vol + VOLUME_STEP > 100) ? 100 : (current_vol + VOLUME_STEP);
        audio_player_set_volume(new_vol);
        snprintf(response->tts_text, sizeof(response->tts_text),
                 "音量已调到%d", new_vol);
        ESP_LOGI(TAG, "Volume up: %d -> %d", current_vol, new_vol);

    } else if (strcmp(result->action, "down") == 0) {
        // 音量减小
        new_vol = (current_vol < VOLUME_STEP) ? 0 : (current_vol - VOLUME_STEP);
        audio_player_set_volume(new_vol);
        snprintf(response->tts_text, sizeof(response->tts_text),
                 "音量已调到%d", new_vol);
        ESP_LOGI(TAG, "Volume down: %d -> %d", current_vol, new_vol);

    } else if (strcmp(result->action, "max") == 0) {
        // 最大音量
        new_vol = 100;
        audio_player_set_volume(new_vol);
        snprintf(response->tts_text, sizeof(response->tts_text), "音量已调到最大");
        ESP_LOGI(TAG, "Volume max: %d -> %d", current_vol, new_vol);

    } else if (strcmp(result->action, "min") == 0) {
        // 最小音量
        new_vol = 10;
        audio_player_set_volume(new_vol);
        snprintf(response->tts_text, sizeof(response->tts_text), "音量已调到最小");
        ESP_LOGI(TAG, "Volume min: %d -> %d", current_vol, new_vol);

    } else if (strcmp(result->action, "mute") == 0) {
        // 静音
        s_volume_before_mute = current_vol;
        new_vol = 0;
        audio_player_set_volume(new_vol);
        snprintf(response->tts_text, sizeof(response->tts_text), "已静音");
        ESP_LOGI(TAG, "Volume mute: %d -> %d", current_vol, new_vol);

    } else if (strcmp(result->action, "unmute") == 0) {
        // 取消静音
        new_vol = s_volume_before_mute > 0 ? s_volume_before_mute : 50;
        audio_player_set_volume(new_vol);
        snprintf(response->tts_text, sizeof(response->tts_text),
                 "已恢复音量到%d", new_vol);
        ESP_LOGI(TAG, "Volume unmute: %d -> %d", current_vol, new_vol);

    } else if (strcmp(result->action, "set") == 0) {
        // 设置指定音量
        int target_vol = result->param_int;
        if (target_vol < 0 || target_vol > 100) {
            response->success = false;
            snprintf(response->tts_text, sizeof(response->tts_text),
                     "音量值应该在0到100之间");
            ESP_LOGW(TAG, "Invalid volume value: %d", target_vol);
        } else {
            new_vol = (uint8_t)target_vol;
            audio_player_set_volume(new_vol);
            snprintf(response->tts_text, sizeof(response->tts_text),
                     "音量已调到%d", new_vol);
            ESP_LOGI(TAG, "Volume set: %d -> %d", current_vol, new_vol);
        }

    } else {
        // 未知动作，返回当前音量
        snprintf(response->tts_text, sizeof(response->tts_text),
                 "当前音量是%d", current_vol);
        ESP_LOGI(TAG, "Volume query: %d", current_vol);
    }

    // 显示文本
    snprintf(response->display_text, sizeof(response->display_text),
             "音量: %d", new_vol);

    return ESP_OK;
}
