idf_component_register(SRCS "web_server.c"
                    INCLUDE_DIRS "include" "."
                    REQUIRES esp_http_server wifi_manager display services esp_timer esp_system spi_flash freertos chat api_storage json)
