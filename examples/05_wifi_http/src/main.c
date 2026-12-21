#include <stdbool.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_http_client.h"
#include "esp_err.h"
#include "esp_log.h"
#include "wifi.h"

static const char *TAG = "http_demo";

static esp_err_t http_event_handler(esp_http_client_event_t *evt)
{
    if (evt->event_id == HTTP_EVENT_ON_DATA && evt->user_data != NULL) {
        int *total_len = (int *)evt->user_data;
        *total_len += evt->data_len;
    }
    return ESP_OK;
}

void app_main(void)
{
    wifi_start();
    while (true) {
        if (!wifi_wait_connected(10000)) {
            ESP_LOGW(TAG, "Still waiting for Wi-Fi...");
            continue;
        }

        int received_len = 0;
        esp_http_client_config_t config = {
            .url = "http://example.com/",
            .method = HTTP_METHOD_GET,
            .timeout_ms = 5000,
            .event_handler = http_event_handler,
            .user_data = &received_len,
        };
        esp_http_client_handle_t client = esp_http_client_init(&config);
        if (client == NULL) {
            ESP_LOGE(TAG, "Cannot create HTTP client");
            vTaskDelay(pdMS_TO_TICKS(5000));
            continue;
        }

        esp_err_t err = esp_http_client_perform(client);
        if (err == ESP_OK) {
            ESP_LOGI(TAG, "HTTP status=%d, content_length=%lld, chunked=%d, received_len=%d",
                     esp_http_client_get_status_code(client),
                     (long long)esp_http_client_get_content_length(client),
                     esp_http_client_is_chunked_response(client),
                     received_len);
        } else {
            ESP_LOGW(TAG, "HTTP failed: %s", esp_err_to_name(err));
        }
        ESP_ERROR_CHECK(esp_http_client_cleanup(client));
        vTaskDelay(pdMS_TO_TICKS(15000));
    }
}
