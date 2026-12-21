idf_component_register(SRCS "main.c" "wifi.c" INCLUDE_DIRS "."
    REQUIRES freertos log nvs_flash esp_netif esp_event esp_wifi esp_http_client)
