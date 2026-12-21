idf_component_register(SRCS "main.c" "wifi.c" "oled.c" INCLUDE_DIRS "."
    REQUIRES esp_driver_gpio esp_driver_i2c freertos log
             nvs_flash esp_netif esp_event esp_wifi)
