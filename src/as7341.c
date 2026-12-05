#include "as7341.h"
#include "pico/stdlib.h"

// Registradores do AS7341 (datasheet ams-OSRAM)
#define REG_ENABLE   0x80
#define REG_ATIME    0x81
#define REG_CFG1     0xAA   // Ganho (AGAIN)
#define REG_CFG6     0xAF   // Comando do SMUX
#define REG_ASTEP_L  0xCA
#define REG_ASTEP_H  0xCB
#define REG_STATUS2  0xA3
#define REG_CH0_DATA 0x95   // Primeiro registrador de dados (6 canais x 2 bytes)
#define REG_ID       0x92
#define REG_CONFIG   0x70   // bit3 = LED_SEL
#define REG_LED      0x74   // bit7 = LED_ACT, bits[6:0] = corrente
#define REG_CFG0     0xA9   // bit4 = seleciona o banco baixo de registradores

#define ENABLE_PON    0x01
#define ENABLE_SP_EN  0x02
#define ENABLE_SMUXEN 0x10

static bool write_reg(i2c_inst_t *i2c, uint8_t reg, uint8_t value) {
    uint8_t buf[2] = { reg, value };
    return i2c_write_blocking(i2c, AS7341_ADDR, buf, 2, false) == 2;
}

static bool read_reg(i2c_inst_t *i2c, uint8_t reg, uint8_t *value) {
    if (i2c_write_blocking(i2c, AS7341_ADDR, &reg, 1, true) != 1) return false;
    return i2c_read_blocking(i2c, AS7341_ADDR, value, 1, false) == 1;
}

// SMUX para ler F1-F4, Clear e NIR (configuração padrão do fabricante)
static void smux_config_low_channels(i2c_inst_t *i2c) {
    write_reg(i2c, 0x00, 0x30);
    write_reg(i2c, 0x01, 0x01);
    write_reg(i2c, 0x02, 0x00);
    write_reg(i2c, 0x03, 0x00);
    write_reg(i2c, 0x04, 0x00);
    write_reg(i2c, 0x05, 0x42);
    write_reg(i2c, 0x06, 0x00);
    write_reg(i2c, 0x07, 0x00);
    write_reg(i2c, 0x08, 0x50);
    write_reg(i2c, 0x09, 0x00);
    write_reg(i2c, 0x0A, 0x00);
    write_reg(i2c, 0x0B, 0x00);
    write_reg(i2c, 0x0C, 0x20);
    write_reg(i2c, 0x0D, 0x04);
    write_reg(i2c, 0x0E, 0x00);
    write_reg(i2c, 0x0F, 0x30);
    write_reg(i2c, 0x10, 0x01);
    write_reg(i2c, 0x11, 0x50);
    write_reg(i2c, 0x12, 0x00);
    write_reg(i2c, 0x13, 0x06);
}

bool as7341_init(i2c_inst_t *i2c) {
    uint8_t id = 0;
    if (!read_reg(i2c, REG_ID, &id)) return false;

    write_reg(i2c, REG_ENABLE, ENABLE_PON);
    sleep_ms(2);

    // SMUX: liga os fotodiodos aos canais do ADC
    write_reg(i2c, REG_CFG6, 0x10);   // SMUX_CMD = escrever da RAM
    smux_config_low_channels(i2c);
    write_reg(i2c, REG_ENABLE, ENABLE_PON | ENABLE_SMUXEN);
    sleep_ms(5); // SMUXEN se apaga sozinho ao terminar

    // Integração: ATIME=29, ASTEP=1199 -> ~100 ms (fundo de escala 36000)
    write_reg(i2c, REG_ATIME, 29);
    write_reg(i2c, REG_ASTEP_L, 1199 & 0xFF);
    write_reg(i2c, REG_ASTEP_H, (1199 >> 8) & 0xFF);
    write_reg(i2c, REG_CFG1, AS7341_AGAIN);

    return true;
}

void as7341_set_gain(i2c_inst_t *i2c, uint8_t again) {
    if (again > 10) again = 10;
    write_reg(i2c, REG_CFG1, again);
}

bool as7341_read(i2c_inst_t *i2c, as7341_data_t *out) {
    // Inicia a medição
    uint8_t enable_val;
    if (!read_reg(i2c, REG_ENABLE, &enable_val)) return false;
    write_reg(i2c, REG_ENABLE, enable_val | ENABLE_SP_EN);

    // Espera o dado (STATUS2, bit AVALID = 0x40)
    uint8_t status = 0;
    int tries = 0;
    do {
        sleep_ms(5);
        if (!read_reg(i2c, REG_STATUS2, &status)) return false;
        tries++;
    } while (!(status & 0x40) && tries < 40);

    if (!(status & 0x40)) return false; // timeout

    uint8_t reg = REG_CH0_DATA;
    uint8_t buf[12];
    if (i2c_write_blocking(i2c, AS7341_ADDR, &reg, 1, true) != 1) return false;
    if (i2c_read_blocking(i2c, AS7341_ADDR, buf, 12, false) != 12) return false;

    out->f1    = (uint16_t)(buf[0]  | (buf[1]  << 8));
    out->f2    = (uint16_t)(buf[2]  | (buf[3]  << 8));
    out->f3    = (uint16_t)(buf[4]  | (buf[5]  << 8));
    out->f4    = (uint16_t)(buf[6]  | (buf[7]  << 8));
    out->clear = (uint16_t)(buf[8]  | (buf[9]  << 8));
    out->nir   = (uint16_t)(buf[10] | (buf[11] << 8));
    return true;
}

// SMUX para ler F5-F8, Clear e NIR
static void smux_config_high_channels(i2c_inst_t *i2c) {
    write_reg(i2c, 0x00, 0x00);
    write_reg(i2c, 0x01, 0x00);
    write_reg(i2c, 0x02, 0x00);
    write_reg(i2c, 0x03, 0x40);
    write_reg(i2c, 0x04, 0x02);
    write_reg(i2c, 0x05, 0x00);
    write_reg(i2c, 0x06, 0x10);
    write_reg(i2c, 0x07, 0x03);
    write_reg(i2c, 0x08, 0x50);
    write_reg(i2c, 0x09, 0x10);
    write_reg(i2c, 0x0A, 0x03);
    write_reg(i2c, 0x0B, 0x00);
    write_reg(i2c, 0x0C, 0x00);
    write_reg(i2c, 0x0D, 0x00);
    write_reg(i2c, 0x0E, 0x24);
    write_reg(i2c, 0x0F, 0x00);
    write_reg(i2c, 0x10, 0x00);
    write_reg(i2c, 0x11, 0x50);
    write_reg(i2c, 0x12, 0x00);
    write_reg(i2c, 0x13, 0x06);
}

static void switch_smux(i2c_inst_t *i2c, bool high_channels) {
    write_reg(i2c, REG_CFG6, 0x10); // SMUX_CMD = escrever da RAM
    if (high_channels) {
        smux_config_high_channels(i2c);
    } else {
        smux_config_low_channels(i2c);
    }
    uint8_t enable_val = 0;
    read_reg(i2c, REG_ENABLE, &enable_val);
    write_reg(i2c, REG_ENABLE, enable_val | ENABLE_SMUXEN);
    sleep_ms(5);
}

static bool trigger_and_wait(i2c_inst_t *i2c) {
    uint8_t enable_val = 0;
    if (!read_reg(i2c, REG_ENABLE, &enable_val)) return false;
    write_reg(i2c, REG_ENABLE, enable_val | ENABLE_SP_EN);

    uint8_t status = 0;
    int tries = 0;
    do {
        sleep_ms(5);
        if (!read_reg(i2c, REG_STATUS2, &status)) return false;
        tries++;
    } while (!(status & 0x40) && tries < 40);

    return (status & 0x40) != 0;
}

static bool read_6_channels(i2c_inst_t *i2c, uint16_t out[6]) {
    uint8_t reg = REG_CH0_DATA;
    uint8_t buf[12];
    if (i2c_write_blocking(i2c, AS7341_ADDR, &reg, 1, true) != 1) return false;
    if (i2c_read_blocking(i2c, AS7341_ADDR, buf, 12, false) != 12) return false;
    for (int i = 0; i < 6; i++) {
        out[i] = (uint16_t)(buf[i * 2] | (buf[i * 2 + 1] << 8));
    }
    return true;
}

bool as7341_read_full(i2c_inst_t *i2c, as7341_full_data_t *out) {
    uint16_t low[6];
    uint16_t high[6];

    switch_smux(i2c, false); // canais baixos: F1-F4, Clear, NIR
    if (!trigger_and_wait(i2c)) return false;
    if (!read_6_channels(i2c, low)) return false;

    switch_smux(i2c, true); // canais altos: F5-F8, Clear, NIR
    if (!trigger_and_wait(i2c)) return false;
    if (!read_6_channels(i2c, high)) return false;

    out->f1 = low[0];
    out->f2 = low[1];
    out->f3 = low[2];
    out->f4 = low[3];
    out->clear = low[4]; // usa o Clear da primeira leitura
    out->f5 = high[0];
    out->f6 = high[1];
    out->f7 = high[2];
    out->f8 = high[3];
    out->nir = high[5];

    switch_smux(i2c, false); // deixa nos canais baixos para as7341_read()
    return true;
}

void as7341_set_led(i2c_inst_t *i2c, bool on, uint8_t current_step) {
    // CONFIG (0x70) e LED (0x74) só respondem com o banco baixo ativo (bit4 de CFG0)
    uint8_t cfg0 = 0;
    read_reg(i2c, REG_CFG0, &cfg0);
    write_reg(i2c, REG_CFG0, cfg0 | 0x10); // ativa banco baixo

    // LED_SEL (bit3 de CONFIG): o registrador LED controla o LED
    uint8_t cfg = 0;
    read_reg(i2c, REG_CONFIG, &cfg);
    write_reg(i2c, REG_CONFIG, cfg | 0x08);

    if (on) {
        if (current_step > 127) current_step = 127;
        write_reg(i2c, REG_LED, 0x80 | current_step); // bit7=1 acende
    } else {
        write_reg(i2c, REG_LED, 0x00);
    }

    // volta ao banco normal
    read_reg(i2c, REG_CFG0, &cfg0);
    write_reg(i2c, REG_CFG0, cfg0 & ~0x10);
}
