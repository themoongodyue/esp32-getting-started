#include <stdbool.h>
#include <stdint.h>
#include <inttypes.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "esp_err.h"
#include "esp_log.h"

#define LED_GPIO GPIO_NUM_18
#define BUTTON_GPIO GPIO_NUM_19
#define DEBOUNCE_MS 30
static const char *TAG = "button";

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

    bool led_on = false;
    uint32_t press_count = 0;
    int last_read = gpio_get_level(BUTTON_GPIO);
    int stable_level = last_read;
    TickType_t last_change = xTaskGetTickCount();

    ESP_LOGI(TAG, "Press the button to toggle the LED");
    while (true) {
        int current = gpio_get_level(BUTTON_GPIO);
        TickType_t now = xTaskGetTickCount();
        if (current != last_read) {
            last_read = current;
            last_change = now;
        }
        if (current != stable_level &&
            (TickType_t)(now - last_change) >= pdMS_TO_TICKS(DEBOUNCE_MS)) {
            stable_level = current;
            if (stable_level == 0) {
                led_on = !led_on;
                press_count++;
                ESP_ERROR_CHECK(gpio_set_level(LED_GPIO, led_on));
                ESP_LOGI(TAG, "press=%" PRIu32 ", LED=%s",
                         press_count, led_on ? "ON" : "OFF");
            }
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
