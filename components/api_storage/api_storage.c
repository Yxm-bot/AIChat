/**
 * @file api_storage.c
 * @brief API Key storage implementation using NVS
 */

#include "api_storage.h"
#include <string.h>
#include <stdlib.h>
#include "nvs_flash.h"
#include "nvs.h"
#include "esp_log.h"

static const char *TAG = "API_STORAGE";
#define NVS_NAMESPACE "api_keys"
#define MAX_KEY_LENGTH 128

esp_err_t api_storage_init(void)
{
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "NVS partition truncated, erasing...");
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    return ret;
}

esp_err_t api_storage_save(const char *key_name, const char *key_value)
{
    if (!key_name || !key_value) {
        return ESP_ERR_INVALID_ARG;
    }

    nvs_handle_t handle;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to open NVS: %s", esp_err_to_name(err));
        return err;
    }

    err = nvs_set_str(handle, key_name, key_value);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to save key [%s]: %s", key_name, esp_err_to_name(err));
        nvs_close(handle);
        return err;
    }

    err = nvs_commit(handle);
    nvs_close(handle);

    if (err == ESP_OK) {
        ESP_LOGI(TAG, "API key [%s] saved successfully (length=%d)", key_name, strlen(key_value));
    }
    return err;
}

char* api_storage_load(const char *key_name)
{
    if (!key_name) {
        return NULL;
    }

    nvs_handle_t handle;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READONLY, &handle);
    if (err != ESP_OK) {
        ESP_LOGD(TAG, "Failed to open NVS for reading: %s", esp_err_to_name(err));
        return NULL;
    }

    // First get the required size
    size_t required_size = 0;
    err = nvs_get_str(handle, key_name, NULL, &required_size);
    if (err != ESP_OK) {
        ESP_LOGD(TAG, "Key [%s] not found", key_name);
        nvs_close(handle);
        return NULL;
    }

    // Allocate buffer and read
    char *value = (char*)malloc(required_size);
    if (!value) {
        ESP_LOGE(TAG, "Failed to allocate memory for key");
        nvs_close(handle);
        return NULL;
    }

    err = nvs_get_str(handle, key_name, value, &required_size);
    nvs_close(handle);

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to read key [%s]: %s", key_name, esp_err_to_name(err));
        free(value);
        return NULL;
    }

    ESP_LOGI(TAG, "API key [%s] loaded (length=%d)", key_name, strlen(value));
    return value;
}

esp_err_t api_storage_delete(const char *key_name)
{
    if (!key_name) {
        return ESP_ERR_INVALID_ARG;
    }

    nvs_handle_t handle;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to open NVS: %s", esp_err_to_name(err));
        return err;
    }

    err = nvs_erase_key(handle, key_name);
    if (err == ESP_OK) {
        nvs_commit(handle);
        ESP_LOGI(TAG, "API key [%s] deleted", key_name);
    } else if (err == ESP_ERR_NVS_NOT_FOUND) {
        ESP_LOGD(TAG, "Key [%s] not found, nothing to delete", key_name);
        err = ESP_OK;  // Not an error if key doesn't exist
    }

    nvs_close(handle);
    return err;
}

bool api_storage_exists(const char *key_name)
{
    if (!key_name) {
        return false;
    }

    nvs_handle_t handle;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READONLY, &handle);
    if (err != ESP_OK) {
        return false;
    }

    size_t required_size = 0;
    err = nvs_get_str(handle, key_name, NULL, &required_size);
    nvs_close(handle);

    return (err == ESP_OK && required_size > 0);
}
