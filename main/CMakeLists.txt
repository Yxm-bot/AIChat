idf_component_register(SRCS "led_main.c"
                    INCLUDE_DIRS ""
                    REQUIRES wifi_manager display web_server services chat api_storage voice_recognition audio_player xfyun_tts intent_dispatcher)
