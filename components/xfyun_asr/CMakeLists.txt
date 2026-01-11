idf_component_register(SRCS "xfyun_asr.c"
                    INCLUDE_DIRS "include"
                    REQUIRES esp_websocket_client mbedtls json freertos esp_event)
