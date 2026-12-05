#include "ssd1306.h"
#include "pico/stdlib.h"
#include <ctype.h>
#include <string.h>

// Driver do SH1107 (OLED 128x128), endereçamento por páginas (16 páginas de 8 linhas).

static uint8_t buffer[SSD1306_WIDTH * SSD1306_HEIGHT / 8]; // 2048 bytes

// Fonte 5x7, ASCII 32 (' ') a 90 ('Z'). 5 colunas por caractere; bit 0 = linha de cima.
#define FONT_FIRST 32
#define FONT_LAST  90
static const uint8_t FONT[][5] = {
    {0x00,0x00,0x00,0x00,0x00}, // ' '
    {0x00,0x00,0x5F,0x00,0x00}, // !
    {0x00,0x07,0x00,0x07,0x00}, // "
    {0x14,0x7F,0x14,0x7F,0x14}, // #
    {0x24,0x2A,0x7F,0x2A,0x12}, // $
    {0x23,0x13,0x08,0x64,0x62}, // %
    {0x36,0x49,0x56,0x20,0x50}, // &
    {0x00,0x08,0x07,0x03,0x00}, // '
    {0x00,0x1C,0x22,0x41,0x00}, // (
    {0x00,0x41,0x22,0x1C,0x00}, // )
    {0x2A,0x1C,0x7F,0x1C,0x2A}, // *
    {0x08,0x08,0x3E,0x08,0x08}, // +
    {0x00,0x80,0x70,0x30,0x00}, // ,
    {0x08,0x08,0x08,0x08,0x08}, // -
    {0x00,0x00,0x60,0x60,0x00}, // .
    {0x20,0x10,0x08,0x04,0x02}, // /
    {0x3E,0x51,0x49,0x45,0x3E}, // 0
    {0x00,0x42,0x7F,0x40,0x00}, // 1
    {0x72,0x49,0x49,0x49,0x46}, // 2
    {0x21,0x41,0x49,0x4D,0x33}, // 3
    {0x18,0x14,0x12,0x7F,0x10}, // 4
    {0x27,0x45,0x45,0x45,0x39}, // 5
    {0x3C,0x4A,0x49,0x49,0x31}, // 6
    {0x41,0x21,0x11,0x09,0x07}, // 7
    {0x36,0x49,0x49,0x49,0x36}, // 8
    {0x46,0x49,0x49,0x29,0x1E}, // 9
    {0x00,0x00,0x14,0x00,0x00}, // :
    {0x00,0x40,0x34,0x00,0x00}, // ;
    {0x00,0x08,0x14,0x22,0x41}, // <
    {0x14,0x14,0x14,0x14,0x14}, // =
    {0x00,0x41,0x22,0x14,0x08}, // >
    {0x02,0x01,0x51,0x09,0x06}, // ?
    {0x32,0x49,0x79,0x41,0x3E}, // @
    {0x7E,0x11,0x11,0x11,0x7E}, // A
    {0x7F,0x49,0x49,0x49,0x36}, // B
    {0x3E,0x41,0x41,0x41,0x22}, // C
    {0x7F,0x41,0x41,0x22,0x1C}, // D
    {0x7F,0x49,0x49,0x49,0x41}, // E
    {0x7F,0x09,0x09,0x09,0x01}, // F
    {0x3E,0x41,0x49,0x49,0x7A}, // G
    {0x7F,0x08,0x08,0x08,0x7F}, // H
    {0x00,0x41,0x7F,0x41,0x00}, // I
    {0x20,0x40,0x41,0x3F,0x01}, // J
    {0x7F,0x08,0x14,0x22,0x41}, // K
    {0x7F,0x40,0x40,0x40,0x40}, // L
    {0x7F,0x02,0x0C,0x02,0x7F}, // M
    {0x7F,0x04,0x08,0x10,0x7F}, // N
    {0x3E,0x41,0x41,0x41,0x3E}, // O
    {0x7F,0x09,0x09,0x09,0x06}, // P
    {0x3E,0x41,0x51,0x21,0x5E}, // Q
    {0x7F,0x09,0x19,0x29,0x46}, // R
    {0x46,0x49,0x49,0x49,0x31}, // S
    {0x01,0x01,0x7F,0x01,0x01}, // T
    {0x3F,0x40,0x40,0x40,0x3F}, // U
    {0x1F,0x20,0x40,0x20,0x1F}, // V
    {0x3F,0x40,0x38,0x40,0x3F}, // W
    {0x63,0x14,0x08,0x14,0x63}, // X
    {0x07,0x08,0x70,0x08,0x07}, // Y
    {0x61,0x51,0x49,0x45,0x43}, // Z
};

static const uint8_t *glyph_for(char c) {
    c = (char)toupper((unsigned char)c);
    if (c < FONT_FIRST || c > FONT_LAST) c = ' ';
    return FONT[c - FONT_FIRST];
}

static void write_cmd(i2c_inst_t *i2c, uint8_t cmd) {
    uint8_t buf[2] = { 0x00, cmd };
    i2c_write_blocking(i2c, SSD1306_ADDR, buf, 2, false);
}

void ssd1306_init(i2c_inst_t *i2c) {
    static const uint8_t init_seq[] = {
        0xAE,       // display off
        0xA8, 0x7F, // multiplex ratio = 128 (127+1)
        0xD3, 0x00, // display offset = 0
        0xDC, 0x00, // display start line = 0 (comando do SH1107)
        0xAD, 0x8B, // charge pump interno ligado
        0x20,       // modo de memória
        0xA0,       // segment remap normal
        0xC0,       // COM scan direction normal
        0xD9, 0xF1, // precharge (VCC interno)
        0xDB, 0x35, // vcom deselect level
        0xA4,       // mostra a RAM
        0xA6,       // sem inverter
        0x2E,       // sem scroll
        0x81, 0x2F, // contraste
        0xAF,       // display ON
    };
    for (size_t i = 0; i < sizeof(init_seq); i++) {
        write_cmd(i2c, init_seq[i]);
    }
    ssd1306_clear();
}

void ssd1306_clear(void) {
    memset(buffer, 0, sizeof(buffer));
}

void ssd1306_set_pixel(int x, int y, bool on) {
    if (x < 0 || x >= SSD1306_WIDTH || y < 0 || y >= SSD1306_HEIGHT) return;
    uint8_t *p = &buffer[(y / 8) * SSD1306_WIDTH + x];
    if (on) *p |=  (uint8_t)(1u << (y & 7));
    else    *p &= (uint8_t)~(1u << (y & 7));
}

void ssd1306_fill_rect(int x, int y, int w, int h, bool on) {
    for (int yy = y; yy < y + h; yy++) {
        for (int xx = x; xx < x + w; xx++) {
            ssd1306_set_pixel(xx, yy, on);
        }
    }
}

void ssd1306_draw_rect(int x, int y, int w, int h) {
    ssd1306_fill_rect(x, y, w, 1, true);
    ssd1306_fill_rect(x, y + h - 1, w, 1, true);
    ssd1306_fill_rect(x, y, 1, h, true);
    ssd1306_fill_rect(x + w - 1, y, 1, h, true);
}

void ssd1306_hline(int x, int y, int w) {
    ssd1306_fill_rect(x, y, w, 1, true);
}

// Letras suavizadas: Scale2x preenche os cantos das diagonais, então as curvas
// (0, 2, 3, 6, 8, 9, S, C...) ficam arredondadas.
#define SM_MAX_F 8                       // fator máximo (8x)
#define SM_W (5 * SM_MAX_F)
#define SM_H (7 * SM_MAX_F)
static uint8_t sm_a[SM_H][SM_W], sm_b[SM_H][SM_W];

static inline uint8_t sm_get(uint8_t (*m)[SM_W], int w, int h, int x, int y) {
    return (x < 0 || y < 0 || x >= w || y >= h) ? 0 : m[y][x];
}

// Dobra a imagem (w x h -> 2w x 2h) suavizando as diagonais.
static void scale2x(uint8_t (*src)[SM_W], uint8_t (*dst)[SM_W], int w, int h) {
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            uint8_t p = src[y][x];
            uint8_t a = sm_get(src, w, h, x, y - 1);   // cima
            uint8_t b = sm_get(src, w, h, x + 1, y);   // direita
            uint8_t c = sm_get(src, w, h, x - 1, y);   // esquerda
            uint8_t d = sm_get(src, w, h, x, y + 1);   // baixo
            dst[2 * y][2 * x]         = (c == a && c != d && a != b) ? a : p;
            dst[2 * y][2 * x + 1]     = (a == b && a != c && b != d) ? b : p;
            dst[2 * y + 1][2 * x]     = (d == c && d != b && c != a) ? c : p;
            dst[2 * y + 1][2 * x + 1] = (b == d && b != a && d != c) ? d : p;
        }
    }
}

static void draw_char_scaled(int x, int y, char c, int scale) {
    const uint8_t *cols = glyph_for(c);
    if (scale <= 1) {
        for (int col = 0; col < 5; col++)
            for (int row = 0; row < 7; row++)
                if (cols[col] & (1u << row)) ssd1306_set_pixel(x + col, y + row, true);
        return;
    }
    // dobra (2x, 4x ou 8x) até passar da escala pedida e ajusta ao tamanho final
    int f = 2;
    while (f < scale && f < SM_MAX_F) f *= 2;
    for (int row = 0; row < 7; row++)
        for (int col = 0; col < 5; col++)
            sm_a[row][col] = (cols[col] >> row) & 1u;
    uint8_t (*cur)[SM_W] = sm_a;
    uint8_t (*oth)[SM_W] = sm_b;
    int w = 5, h = 7;
    for (int k = 2; k <= f; k *= 2) {
        scale2x(cur, oth, w, h);
        uint8_t (*t)[SM_W] = cur; cur = oth; oth = t;
        w *= 2; h *= 2;
    }
    for (int ty = 0; ty < 7 * scale; ty++) {
        int sy = ((2 * ty + 1) * f) / (2 * scale);
        for (int tx = 0; tx < 5 * scale; tx++) {
            int sx = ((2 * tx + 1) * f) / (2 * scale);
            if (cur[sy][sx]) ssd1306_set_pixel(x + tx, y + ty, true);
        }
    }
}

int ssd1306_string_width(const char *str, int scale) {
    int n = (int)strlen(str);
    if (n == 0) return 0;
    return n * 6 * scale - scale; // 5 colunas + 1 de separação
}

void ssd1306_draw_string_scaled(int x, int y, const char *str, int scale) {
    if (scale < 1) scale = 1;
    int cx = x;
    while (*str) {
        draw_char_scaled(cx, y, *str, scale);
        cx += 6 * scale;
        str++;
    }
}

void ssd1306_draw_string_centered(int y, const char *str, int scale) {
    int x = (SSD1306_WIDTH - ssd1306_string_width(str, scale)) / 2;
    if (x < 0) x = 0;
    ssd1306_draw_string_scaled(x, y, str, scale);
}

void ssd1306_draw_string(int x, int y, const char *str) {
    ssd1306_draw_string_scaled(x, y, str, 1);
}

void ssd1306_show(i2c_inst_t *i2c) {
    int pages = SSD1306_HEIGHT / 8; // 16 páginas para 128 linhas

    for (int page = 0; page < pages; page++) {
        write_cmd(i2c, 0xB0 | page);       // página atual
        write_cmd(i2c, 0x00);              // coluna baixa = 0
        write_cmd(i2c, 0x10);              // coluna alta = 0

        uint8_t tmp[SSD1306_WIDTH + 1];
        tmp[0] = 0x40; // byte de controle: dados
        memcpy(&tmp[1], &buffer[page * SSD1306_WIDTH], SSD1306_WIDTH);
        i2c_write_blocking(i2c, SSD1306_ADDR, tmp, SSD1306_WIDTH + 1, false);
    }
}
