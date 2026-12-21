#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

void wifi_start(void);
bool wifi_wait_connected(uint32_t timeout_ms);
bool wifi_is_connected(void);
void wifi_get_ip(char *output, size_t output_size);
