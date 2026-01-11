idf_component_register(SRCS "deepseek_provider.c" "ai_provider.c" "qianwen_provider.c"
                    INCLUDE_DIRS "include"
                    REQUIRES esp_http_client json api_storage esp-tls)
