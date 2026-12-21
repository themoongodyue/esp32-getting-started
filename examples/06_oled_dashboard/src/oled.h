#pragma once

void oled_init(void);
void oled_clear(void);
void oled_text(unsigned page, unsigned x, const char *text);
void oled_render(void);
