#include <stdbool.h>
#include <stdint.h>
#include <inttypes.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "driver/gpio.h"
#include "esp_attr.h"
#include "esp_err.h"
#include "esp_log.h"

#define LED_GPIO GPIO_NUM_18
#define BUTTON_GPIO GPIO_NUM_19
#define DEBOUNCE_MS 30
#define ESP_INTR_FLAG_DEFAULT 0

static const char *TAG = "gpio_irq";
static QueueHandle_t irq_queue;

typedef struct {
    gpio_num_t gpio_num;
    uint32_t raw_irq_seq;
    TickType_t irq_tick;
} button_irq_event_t;

/*
 * GPIO 下降沿中断服务程序（ISR，中断上半部）
 * 注意：ISR 必须尽量短小，绝不能调用 ESP_LOGI、vTaskDelay 或普通 xQueueSend。
 */
static void IRAM_ATTR button_isr_handler(void *arg)
{
    static uint32_t raw_irq_seq = 0;
    raw_irq_seq++;

    button_irq_event_t event = {
        .gpio_num = (gpio_num_t)(uintptr_t)arg,
        .raw_irq_seq = raw_irq_seq,
        .irq_tick = xTaskGetTickCountFromISR(),
    };

    BaseType_t high_task_wakeup = pdFALSE;
    (void)xQueueSendFromISR(irq_queue, &event, &high_task_wakeup);
    if (high_task_wakeup == pdTRUE) {
        portYIELD_FROM_ISR();
    }
}

/*
 * 中断下半部处理任务：平时阻塞等待队列，不占用 CPU 轮询。
 * 收到边沿中断后等待抖动结束、排空抖动期间的额外边沿，再核对引脚电平。
 */
static void button_irq_task(void *arg)
{
    (void)arg;
    bool led_on = false;
    uint32_t press_count = 0;
    button_irq_event_t event;

    while (true) {
        if (xQueueReceive(irq_queue, &event, portMAX_DELAY) != pdTRUE) {
            continue;
        }

        vTaskDelay(pdMS_TO_TICKS(DEBOUNCE_MS));

        uint32_t latest_seq = event.raw_irq_seq;
        uint32_t extra_edges = 0;
        button_irq_event_t dropped;
        while (xQueueReceive(irq_queue, &dropped, 0) == pdTRUE) {
            latest_seq = dropped.raw_irq_seq;
            extra_edges++;
        }

        if (gpio_get_level(event.gpio_num) == 0) {
            led_on = !led_on;
            press_count++;
            ESP_ERROR_CHECK(gpio_set_level(LED_GPIO, led_on));
            ESP_LOGI(TAG,
                     "press=%" PRIu32 ", LED=%s (gpio=%d, tick=%" PRIu32
                     ", raw_irq=%" PRIu32 ", bounce_filtered=%" PRIu32 ")",
                     press_count, led_on ? "ON" : "OFF",
                     (int)event.gpio_num, (uint32_t)event.irq_tick,
                     latest_seq, extra_edges);
        } else {
            ESP_LOGI(TAG,
                     "Ignored glitch/release bounce (gpio=%d, raw_irq=%" PRIu32
                     ", extra_edges=%" PRIu32 ")",
                     (int)event.gpio_num, latest_seq, extra_edges);
        }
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
        .intr_type = GPIO_INTR_NEGEDGE,
    };
    ESP_ERROR_CHECK(gpio_config(&led_config));
    ESP_ERROR_CHECK(gpio_config(&button_config));
    ESP_ERROR_CHECK(gpio_set_level(LED_GPIO, 0));

    /* 先创建队列与处理任务，再安装中断服务，防止首个中断到达时队列尚未就绪 */
    irq_queue = xQueueCreate(16, sizeof(button_irq_event_t));
    ESP_ERROR_CHECK(irq_queue != NULL ? ESP_OK : ESP_ERR_NO_MEM);

    BaseType_t ret = xTaskCreate(button_irq_task, "button_irq", 3072, NULL, 5, NULL);
    ESP_ERROR_CHECK(ret == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);

    ESP_ERROR_CHECK(gpio_install_isr_service(ESP_INTR_FLAG_DEFAULT));
    ESP_ERROR_CHECK(gpio_isr_handler_add(
        BUTTON_GPIO, button_isr_handler, (void *)(uintptr_t)BUTTON_GPIO));

    ESP_LOGI(TAG, "GPIO interrupt ready on GPIO %d (falling edge)", BUTTON_GPIO);
}
