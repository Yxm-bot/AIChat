/**
 * @file ai_provider.c
 * @brief AI provider factory and common functions
 */

#include "ai_provider.h"
#include "qianwen_provider.h"
#include "deepseek_provider.h"
#include <stdlib.h>
#include <string.h>
#include "esp_log.h"

static const char *TAG = "AI_PROVIDER";

ai_provider_t* ai_provider_create(ai_provider_type_t type)
{
    ai_provider_t *provider = (ai_provider_t*)calloc(1, sizeof(ai_provider_t));
    if (!provider) {
        ESP_LOGE(TAG, "Failed to allocate provider");
        return NULL;
    }

    provider->type = type;

    switch (type) {
        case AI_PROVIDER_QIANWEN:
            provider->ops = qianwen_get_ops();
            break;

        case AI_PROVIDER_OPENAI:
            // TODO: Implement OpenAI provider
            ESP_LOGW(TAG, "OpenAI provider not implemented yet");
            free(provider);
            return NULL;

        case AI_PROVIDER_DEEPSEEK:
            provider->ops = deepseek_get_ops();
            break;

        default:
            ESP_LOGE(TAG, "Unknown provider type: %d", type);
            free(provider);
            return NULL;
    }

    ESP_LOGI(TAG, "Created provider: %s", provider->ops->get_name());
    return provider;
}

esp_err_t ai_provider_init(ai_provider_t *provider, const ai_config_t *config)
{
    if (!provider || !provider->ops || !provider->ops->init) {
        return ESP_ERR_INVALID_ARG;
    }

    return provider->ops->init(config);
}

esp_err_t ai_provider_chat(ai_provider_t *provider, const char *input,
                            char *output, size_t output_size)
{
    if (!provider || !provider->ops || !provider->ops->chat) {
        if (output && output_size > 0) {
            snprintf(output, output_size, "Error: Invalid provider");
        }
        return ESP_ERR_INVALID_ARG;
    }

    return provider->ops->chat(input, output, output_size);
}

esp_err_t ai_provider_chat_with_history(ai_provider_t *provider,
                                         const ai_message_t *history, int history_count,
                                         const char *input, char *output, size_t output_size)
{
    if (!provider || !provider->ops || !provider->ops->chat_with_history) {
        if (output && output_size > 0) {
            snprintf(output, output_size, "Error: Invalid provider");
        }
        return ESP_ERR_INVALID_ARG;
    }

    return provider->ops->chat_with_history(history, history_count, input, output, output_size);
}

void ai_provider_destroy(ai_provider_t *provider)
{
    if (!provider) return;

    if (provider->ops && provider->ops->deinit) {
        provider->ops->deinit();
    }

    free(provider);
    ESP_LOGI(TAG, "Provider destroyed");
}

const char* ai_provider_get_name(ai_provider_t *provider)
{
    if (!provider || !provider->ops || !provider->ops->get_name) {
        return "Unknown";
    }
    return provider->ops->get_name();
}

bool ai_provider_is_ready(ai_provider_t *provider)
{
    if (!provider || !provider->ops || !provider->ops->is_ready) {
        return false;
    }
    return provider->ops->is_ready();
}

ai_config_t ai_provider_get_default_config(ai_provider_type_t type)
{
    switch (type) {
        case AI_PROVIDER_QIANWEN:
            return qianwen_get_default_config();

        case AI_PROVIDER_DEEPSEEK:
            return deepseek_get_default_config();

        default: {
            ai_config_t empty = {0};
            return empty;
        }
    }
}

// ============ Model Selection API Implementation ============

int ai_provider_get_models(ai_provider_t *provider, ai_model_info_t *models, int max_count)
{
    if (!provider || !provider->ops || !provider->ops->get_models) {
        return -1;
    }
    return provider->ops->get_models(models, max_count);
}

esp_err_t ai_provider_set_model(ai_provider_t *provider, const char *model_id)
{
    if (!provider || !provider->ops || !provider->ops->set_model) {
        return ESP_ERR_INVALID_ARG;
    }
    return provider->ops->set_model(model_id);
}

const char* ai_provider_get_current_model(ai_provider_t *provider)
{
    if (!provider || !provider->ops || !provider->ops->get_current_model) {
        return "unknown";
    }
    return provider->ops->get_current_model();
}
