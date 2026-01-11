idf_component_register(SRCS "voice_recognition.c"
                    INCLUDE_DIRS "include"
                    REQUIRES audio_recorder xfyun_asr xfyun_tts display chat freertos)
