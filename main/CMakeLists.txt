idf_component_register(
    SRCS "main.c" "wifi_manager.c" "thingsboard.c"
    INCLUDE_DIRS "." "../config"
    REQUIRES esp_http_client esp_wifi nvs_flash mqtt
)