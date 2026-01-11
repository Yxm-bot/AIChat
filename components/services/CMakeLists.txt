idf_component_register(SRCS "time_service.c" "weather_service.c"
                    INCLUDE_DIRS "include"
                    REQUIRES esp_http_client esp_netif lwip display json)
