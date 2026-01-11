idf_component_register(SRCS "chat_service.c" "text_processor.c" "oled_output.c"
                    INCLUDE_DIRS "include"
                    REQUIRES ai_providers display api_storage json freertos)
