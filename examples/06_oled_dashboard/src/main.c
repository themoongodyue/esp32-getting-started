#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>
#include <inttypes.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "driver/gpio.h"
#include "esp_err.h"
#include "esp_log.h"
#include "wifi.h"
#include "oled.h"

#define LED_GPIO GPIO_NUM_18
#define BUTTON_GPIO GPIO_NUM_19
static const char *TAG = "dashboard";
static QueueHandle_t button_queue;

static void button_task(void *arg)
{
    (void)arg;
    int last_read = gpio_get_level(BUTTON_GPIO);
    int stable_level = last_read;
    TickType_t last_change = xTaskGetTickCount();
    while (true) {
        int current = gpio_get_level(BUTTON_GPIO);
        TickType_t now = xTaskGetTickCount();
        if (current != last_read) {
            last_read = current;
            last_change = now;
        }
        if (current != stable_level &&
            (TickType_t)(now - last_change) >= pdMS_TO_TICKS(30)) {
            stable_level = current;
            if (stable_level == 0) {
                uint8_t event = 1;
                if (xQueueSend(button_queue, &event, 0) != pdTRUE) {
                    ESP_LOGW(TAG, "Queue full: button event dropped");
                }
            }
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

static void dashboard_task(void *arg)
{
    (void)arg;
    bool led_on = false;
    uint32_t press_count = 0;
    while (true) {
        uint8_t event;
        while (xQueueReceive(button_queue, &event, 0) == pdTRUE) {
            if (event == 1) {
                led_on = !led_on;
                press_count++;
                ESP_ERROR_CHECK(gpio_set_level(LED_GPIO, led_on));
                ESP_LOGI(TAG, "press=%" PRIu32 ", LED=%s",
                         press_count, led_on ? "ON" : "OFF");
            }
        }
        char count_text[24];
        char ip_text[16];
        snprintf(count_text, sizeof(count_text), "COUNT %" PRIu32, press_count);
        wifi_get_ip(ip_text, sizeof(ip_text));
        oled_clear();
        oled_text(0, 0, "ESP-IDF DASHBOARD");
        oled_text(2, 0, wifi_is_connected() ? "WIFI UP" : "WIFI DOWN");
        oled_text(3, 0, ip_text);
        oled_text(5, 0, count_text);
        oled_text(6, 0, led_on ? "LED ON" : "LED OFF");
        oled_render();
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

void app_main(void)
{
    gpio_config_t led_config = {
        .pin_bit_mask = 1ULL << LED_GPIO,
        .mode = GPIO_MODE_OUTPUT,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config_t button_config = {
        .pin_bit_mask = 1ULL << BUTTON_GPIO,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&led_config));
    ESP_ERROR_CHECK(gpio_config(&button_config));
    ESP_ERROR_CHECK(gpio_set_level(LED_GPIO, 0));
    oled_init();
    wifi_start();

    button_queue = xQueueCreate(8, sizeof(uint8_t));
    ESP_ERROR_CHECK(button_queue != NULL ? ESP_OK : ESP_ERR_NO_MEM);
    BaseType_t ret = xTaskCreate(button_task, "button", 3072, NULL, 5, NULL);
    ESP_ERROR_CHECK(ret == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
    ret = xTaskCreate(dashboard_task, "dashboard", 4096, NULL, 5, NULL);
    ESP_ERROR_CHECK(ret == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
}
