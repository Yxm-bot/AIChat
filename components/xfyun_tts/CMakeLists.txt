idf_component_register(SRCS "xfyun_tts.c"
                    INCLUDE_DIRS "include"
                    REQUIRES esp_websocket_client mbedtls json freertos esp_event audio_player)
