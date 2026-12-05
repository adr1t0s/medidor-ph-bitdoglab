#ifndef SSD1306_H
#define SSD1306_H

#include "hardware/i2c.h"
#include <stdbool.h>
#include <stdint.h>

// Apesar do nome, este driver usa o protocolo SH1107 (OLED quadrado 128x128).

#define SSD1306_ADDR 0x3C
#define SSD1306_WIDTH 128
#define SSD1306_HEIGHT 128

void ssd1306_init(i2c_inst_t *i2c);
void ssd1306_clear(void);
void ssd1306_show(i2c_inst_t *i2c);

// Texto normal (5x7 px). Minúsculas aparecem como maiúsculas.
void ssd1306_draw_string(int x, int y, const char *str);

// Texto ampliado com curvas suavizadas (Scale2x). scale=2 -> 10x14 px, scale=4 -> 20x28 px.
void ssd1306_draw_string_scaled(int x, int y, const char *str, int scale);

// Igual, centralizado na horizontal.
void ssd1306_draw_string_centered(int y, const char *str, int scale);

// Largura do texto em pixels.
int ssd1306_string_width(const char *str, int scale);

// Primitivas
void ssd1306_set_pixel(int x, int y, bool on);
void ssd1306_fill_rect(int x, int y, int w, int h, bool on);
void ssd1306_draw_rect(int x, int y, int w, int h);   // só a borda
void ssd1306_hline(int x, int y, int w);

#endif
