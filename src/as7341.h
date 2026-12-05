#ifndef AS7341_H
#define AS7341_H

#include "hardware/i2c.h"
#include <stdbool.h>
#include <stdint.h>

#define AS7341_ADDR 0x39

// Ganho do sensor (registrador CFG1): 0=0.5x 1=1x 2=2x 3=4x 4=8x 5=16x 6=32x 7=64x 8=128x
// 128x foi o melhor no escaneamento (sem saturar). Se mudar, recalibre.
#define AS7341_AGAIN  0x08

// Primeiro grupo de leitura (F1-F4, Clear, NIR)
typedef struct {
    uint16_t f1, f2, f3, f4, clear, nir;
} as7341_data_t;

// F1-F8 + Clear + NIR (duas leituras internas)
typedef struct {
    uint16_t f1, f2, f3, f4, f5, f6, f7, f8, clear, nir;
} as7341_full_data_t;

bool as7341_init(i2c_inst_t *i2c);

// Muda o ganho (0=0.5x 1=1x 2=2x 3=4x 4=8x ... 10=512x)
void as7341_set_gain(i2c_inst_t *i2c, uint8_t again);
bool as7341_read(i2c_inst_t *i2c, as7341_data_t *out);

// Lê F1-F8 + Clear + NIR (canais baixos e altos, ~0,25 s no total).
bool as7341_read_full(i2c_inst_t *i2c, as7341_full_data_t *out);

// Liga/desliga o LED do módulo. current_step de 0 a 127 (~1 + current_step*2 mA).
void as7341_set_led(i2c_inst_t *i2c, bool on, uint8_t current_step);

#endif
