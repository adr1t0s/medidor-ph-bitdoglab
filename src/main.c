// Medidor de pH colorimétrico: AS7341 + OLED 128x128 (BitDogLab V7). Veja o README.md.
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include "pico/stdlib.h"
#include "hardware/i2c.h"
#include "hardware/gpio.h"
#include "hardware/adc.h"
#include "as7341.h"
#include "ssd1306.h"

// Pinos
#define I2C1_SDA_PIN 2   // OLED
#define I2C1_SCL_PIN 3
#define I2C0_SDA_PIN 0   // AS7341
#define I2C0_SCL_PIN 1
#define BTN_A_PIN    5
#define BTN_B_PIN    6
#define JOY_Y_PIN    26  // eixo vertical do joystick (ADC0)
#define JOY_Y_ADC    0

#define NUM_MEDIDAS     5   // medidas por série
#define LEITURAS_MEDIDA 8   // leituras por medida (~2 s)
#define CAL_LEITURAS    20  // leituras por ponto de calibração (~5 s)

// Joystick (ADC 12 bits). Se "cima" diminuir o pH, troque para 0.
#define JOY_CIMA_E_VALOR_BAIXO 1
#define JOY_LIMITE_BAIXO 1300
#define JOY_LIMITE_ALTO  2800

#define PH_MAX_PONTOS 29    // pH 0 a 14, de 0,5 em 0,5
#define CAL_MINIMO    1     // pontos mínimos para terminar a calibração
#define LIMITE_NAO_RECONHECIDO 0.08f  // distância relativa máxima; acima disso: NAO RECONHECIDO

// Tabela cor -> pH montada na RAM (f[] = contagens F1-F8)
typedef struct {
    const char *nome;
    float ph;
    float f[8];
} ph_calib_t;

static ph_calib_t PH_TABLE[PH_MAX_PONTOS];
static size_t ph_table_count = 0;
static char nomes_ram[PH_MAX_PONTOS][20];

// Índice da linha mais parecida com a leitura. dist_out: distância relativa a cada linha.
static int ph_mais_proximo(const as7341_full_data_t *d, float dist_out[]) {
    float cru[8] = {
        (float)d->f1, (float)d->f2, (float)d->f3, (float)d->f4,
        (float)d->f5, (float)d->f6, (float)d->f7, (float)d->f8
    };

    int melhor = 0;
    float melhor_dist = -1.0f;
    for (size_t i = 0; i < ph_table_count; i++) {
        float dist = 0.0f, norma = 0.0f;
        for (int c = 0; c < 8; c++) {
            float dif = cru[c] - PH_TABLE[i].f[c];
            dist += dif * dif;
            norma += PH_TABLE[i].f[c] * PH_TABLE[i].f[c];
        }
        dist = sqrtf(dist) / sqrtf(norma > 0.0f ? norma : 1.0f);
        dist_out[i] = dist;
        if (melhor_dist < 0 || dist < melhor_dist) {
            melhor_dist = dist;
            melhor = (int)i;
        }
    }
    return melhor;
}

static int historico_idx[NUM_MEDIDAS]; // linha da PH_TABLE de cada medida (-1 = não reconhecida)
static int num_medidas = 0;

// Média das medidas reconhecidas; false se não houver nenhuma.
static bool media_ph(float *out) {
    float soma = 0.0f;
    int n = 0;
    for (int i = 0; i < num_medidas; i++) {
        if (historico_idx[i] < 0) continue;
        soma += PH_TABLE[historico_idx[i]].ph;
        n++;
    }
    if (n == 0) return false;
    *out = soma / (float)n;
    return true;
}

// Como ph_mais_proximo, mas devolve -1 se a amostra estiver longe de todas as linhas.
static int ph_reconhecer(const as7341_full_data_t *d, float dist[], float *dist_min) {
    int idx = ph_mais_proximo(d, dist);
    *dist_min = dist[idx];
    return (dist[idx] > LIMITE_NAO_RECONHECIDO) ? -1 : idx;
}

// Média de n leituras do AS7341.
static bool medir_media(as7341_full_data_t *out, int *ok_out, int n) {
    long soma_f[8] = {0};
    uint32_t soma_clear = 0, soma_nir = 0;
    int ok = 0;
    for (int rep = 0; rep < n; rep++) {
        as7341_full_data_t t;
        if (as7341_read_full(i2c0, &t)) {
            soma_f[0]+=t.f1; soma_f[1]+=t.f2; soma_f[2]+=t.f3; soma_f[3]+=t.f4;
            soma_f[4]+=t.f5; soma_f[5]+=t.f6; soma_f[6]+=t.f7; soma_f[7]+=t.f8;
            soma_clear += t.clear; soma_nir += t.nir;
            ok++;
        }
    }
    if (ok == 0) return false;
    out->f1=soma_f[0]/ok; out->f2=soma_f[1]/ok; out->f3=soma_f[2]/ok; out->f4=soma_f[3]/ok;
    out->f5=soma_f[4]/ok; out->f6=soma_f[5]/ok; out->f7=soma_f[6]/ok; out->f8=soma_f[7]/ok;
    out->clear=soma_clear/ok; out->nir=soma_nir/ok;
    *ok_out = ok;
    return true;
}

// Fundo de escala = (ATIME+1)*(ASTEP+1) = 36000
#define LIMITE_SATURACAO 30000
static bool saturado(const as7341_full_data_t *d) {
    const uint16_t v[9] = { d->f1, d->f2, d->f3, d->f4, d->f5, d->f6, d->f7, d->f8, d->clear };
    for (int i = 0; i < 9; i++) if (v[i] >= LIMITE_SATURACAO) return true;
    return false;
}

// Telas do OLED (a fonte não tem acentos)

static void desenhar_progresso(int y, int feitas) {
    const int larg = (NUM_MEDIDAS <= 5) ? 20 : 10;
    const int sep  = (NUM_MEDIDAS <= 5) ? 4 : 2;
    int total = NUM_MEDIDAS * larg + (NUM_MEDIDAS - 1) * sep;
    int x0 = (SSD1306_WIDTH - total) / 2;
    for (int i = 0; i < NUM_MEDIDAS; i++) {
        int x = x0 + i * (larg + sep);
        if (i < feitas) ssd1306_fill_rect(x, y, larg, 6, true);
        else            ssd1306_draw_rect(x, y, larg, 6);
    }
}

static void tela_inicio(i2c_inst_t *i2c) {
    char buf[16];
    ssd1306_clear();
    ssd1306_draw_string_centered(8,  "MEDIDOR", 2);
    ssd1306_draw_string_centered(28, "DE PH",   4);
    ssd1306_hline(8, 64, SSD1306_WIDTH - 16);
    ssd1306_draw_string_centered(70, "MEDIDA", 2);
    snprintf(buf, sizeof(buf), "%d/%d", num_medidas + 1, NUM_MEDIDAS);
    ssd1306_draw_string_centered(87, buf, 3);
    desenhar_progresso(111, num_medidas);
    ssd1306_draw_string_centered(121, "B: MEDIR  A: CALIBRAR", 1);
    ssd1306_show(i2c);
}

static void tela_medindo(i2c_inst_t *i2c) {
    ssd1306_clear();
    ssd1306_draw_string_centered(40, "MEDINDO", 2);
    ssd1306_draw_string_centered(66, "...", 3);
    ssd1306_show(i2c);
}

static void tela_resultado(i2c_inst_t *i2c, int idx, int numero) {
    char buf[20];
    ssd1306_clear();
    snprintf(buf, sizeof(buf), "MEDIDA %d/%d", numero, NUM_MEDIDAS);
    ssd1306_draw_string_centered(1, buf, 1);
    desenhar_progresso(12, numero);

    if (idx < 0) {
        ssd1306_draw_string_centered(44, "NAO", 3);
        ssd1306_draw_string_centered(72, "RECONHECIDO", 1);
        if (numero < NUM_MEDIDAS) ssd1306_draw_string_centered(121, "B: PROXIMA", 1);
        ssd1306_show(i2c);
        return;
    }

    ssd1306_draw_string_centered(30, "PH", 2);
    snprintf(buf, sizeof(buf), "%.1f", PH_TABLE[idx].ph);
    int escala = (strlen(buf) <= 3) ? 4 : 3;
    ssd1306_draw_string_centered(52, buf, escala);

    const char *tipo = (PH_TABLE[idx].ph < 6.5f) ? "ACIDO"
                     : (PH_TABLE[idx].ph < 7.5f) ? "NEUTRO" : "BASICO";
    ssd1306_draw_string_centered(92, tipo, 2);

    if (numero < NUM_MEDIDAS) ssd1306_draw_string_centered(121, "B: PROXIMA", 1);
    ssd1306_show(i2c);
}

static void tela_resumo(i2c_inst_t *i2c) {
    char buf[24];
    ssd1306_clear();
    ssd1306_draw_string_centered(1, "RESUMO", 2);
    ssd1306_hline(0, 17, SSD1306_WIDTH);

    for (int i = 0; i < NUM_MEDIDAS && i < num_medidas; i++) {
        int col = i / 5;
        int lin = i % 5;
        bool uma_coluna = (NUM_MEDIDAS <= 5);
        int x_idx = uma_coluna ? 28 : (col == 0) ? 2  : 66;
        int x_val = uma_coluna ? 44 : (col == 0) ? 14 : 80;
        int y = 22 + lin * 16;
        snprintf(buf, sizeof(buf), "%d", i + 1);
        ssd1306_draw_string_scaled(x_idx, y + 4, buf, 1);
        if (historico_idx[i] < 0) snprintf(buf, sizeof(buf), "?");
        else snprintf(buf, sizeof(buf), "%.1f", PH_TABLE[historico_idx[i]].ph);
        ssd1306_draw_string_scaled(x_val, y, buf, 2);
    }

    ssd1306_hline(0, 103, SSD1306_WIDTH);
    float media;
    if (media_ph(&media)) snprintf(buf, sizeof(buf), "MEDIA %.1f", media);
    else                  snprintf(buf, sizeof(buf), "MEDIA --");
    ssd1306_draw_string_centered(106, buf, 2);
    ssd1306_draw_string_centered(121, "B: NOVA  A: CALIBRAR", 1);
    ssd1306_show(i2c);
}

static void imprimir_resumo_serial(void) {
    printf("\n========== RESUMO DE %d MEDIDAS ==========\n", num_medidas);
    for (int i = 0; i < num_medidas; i++) {
        if (historico_idx[i] < 0) printf("  Medida %2d: NAO RECONHECIDO\n", i + 1);
        else printf("  Medida %2d: pH %.1f  (%s)\n", i + 1,
                    PH_TABLE[historico_idx[i]].ph, PH_TABLE[historico_idx[i]].nome);
    }
    float media;
    if (media_ph(&media)) printf("  pH medio: %.2f\n", media);
    else printf("  pH medio: sem dados (nenhuma medida reconhecida)\n");
    printf("==========================================\n\n");
}

// Calibração
static bool cal_usado[PH_MAX_PONTOS];
static float cal_medias[PH_MAX_PONTOS][8];
static int cal_pontos = 0;

static float cal_ph_de_indice(int i) { return (float)i * 0.5f; }

static void tela_calibrar(i2c_inst_t *i2c, int idx) {
    char buf[40];
    ssd1306_clear();
    ssd1306_draw_string_centered(2, "CALIBRAR", 2);
    ssd1306_hline(0, 19, SSD1306_WIDTH);

    snprintf(buf, sizeof(buf), "%.1f", cal_ph_de_indice(idx));
    ssd1306_draw_string_centered(28, buf, 4);
    ssd1306_draw_string_centered(60, "JOYSTICK: +/- 0.5", 1);

    ssd1306_draw_string_centered(74, "B: MEDIR", 2);
    if (cal_usado[idx]) ssd1306_draw_string_centered(94, "(JA SALVO)", 1);

    if (cal_pontos >= CAL_MINIMO) ssd1306_draw_string_centered(112, "A: TERMINAR", 1);
    ssd1306_show(i2c);
}

static void tela_mensagem(i2c_inst_t *i2c, const char *l1, const char *l2, int escala) {
    ssd1306_clear();
    ssd1306_draw_string_centered(36, l1, escala);
    if (l2) ssd1306_draw_string_centered(36 + 8 * escala + 6, l2, 1);
    ssd1306_show(i2c);
}

static int cmp_float(const void *a, const void *b) {
    float x = *(const float *)a, y = *(const float *)b;
    return (x > y) - (x < y);
}

// Média recortada de CAL_LEITURAS leituras. Ignora saturadas e falhas;
// false se sobrar menos da metade (motivo_sat indica se foi saturação).
static bool calibrar_medir(i2c_inst_t *i2c, float ph, float medias_out[8], bool *motivo_sat) {
    float leituras[CAL_LEITURAS][8];
    int validas = 0, saturadas = 0;
    char buf[16];

    for (int k = 0; k < CAL_LEITURAS; k++) {
        ssd1306_clear();
        ssd1306_draw_string_centered(30, "MEDINDO", 2);
        snprintf(buf, sizeof(buf), "%d/%d", k + 1, CAL_LEITURAS);
        ssd1306_draw_string_centered(56, buf, 3);
        ssd1306_show(i2c);

        as7341_full_data_t d = {0};
        if (!as7341_read_full(i2c0, &d)) {
            printf("Calib pH %.1f leitura %d/%d: falha de leitura\n", ph, k + 1, CAL_LEITURAS);
            continue;
        }
        if (saturado(&d)) {
            saturadas++;
            printf("Calib pH %.1f leitura %d/%d: SATURADA (Clear:%u), ignorada\n", ph, k + 1, CAL_LEITURAS, d.clear);
            continue;
        }
        printf("Calib pH %.1f leitura %2d/%d -> F1:%4u F2:%4u F3:%4u F4:%4u F5:%4u F6:%4u F7:%4u F8:%4u Clear:%4u NIR:%4u\n",
               ph, k + 1, CAL_LEITURAS, d.f1, d.f2, d.f3, d.f4, d.f5, d.f6, d.f7, d.f8, d.clear, d.nir);
        leituras[validas][0] = d.f1; leituras[validas][1] = d.f2;
        leituras[validas][2] = d.f3; leituras[validas][3] = d.f4;
        leituras[validas][4] = d.f5; leituras[validas][5] = d.f6;
        leituras[validas][6] = d.f7; leituras[validas][7] = d.f8;
        validas++;
    }

    if (validas < CAL_LEITURAS / 2) { *motivo_sat = (saturadas > 0); return false; }

    // por canal, descarta as 2 menores e as 2 maiores (com 10 ou mais leituras)
    int corte = (validas >= 10) ? 2 : 0;
    for (int c = 0; c < 8; c++) {
        float v[CAL_LEITURAS];
        for (int i = 0; i < validas; i++) v[i] = leituras[i][c];
        qsort(v, validas, sizeof(float), cmp_float);
        float soma = 0.0f;
        for (int i = corte; i < validas - corte; i++) soma += v[i];
        medias_out[c] = soma / (float)(validas - 2 * corte);
    }
    return true;
}

static void calibrar_guardar(int idx, const float medias[8]) {
    if (!cal_usado[idx]) { cal_usado[idx] = true; cal_pontos++; }
    for (int c = 0; c < 8; c++) cal_medias[idx][c] = medias[c];
}

// Monta a PH_TABLE (já ordenada por pH) com os pontos calibrados.
static void ph_table_montar(void) {
    ph_table_count = 0;
    for (int i = 0; i < PH_MAX_PONTOS; i++) {
        if (!cal_usado[i]) continue;
        ph_calib_t *p = &PH_TABLE[ph_table_count++];
        snprintf(nomes_ram[i], sizeof(nomes_ram[i]), "Cal pH %.1f", cal_ph_de_indice(i));
        p->nome = nomes_ram[i];
        p->ph = cal_ph_de_indice(i);
        for (int c = 0; c < 8; c++) p->f[c] = cal_medias[i][c];
    }
}

static void imprimir_tabela_serial(void) {
    printf("\n========== TABELA DE CALIBRACAO (RAM, %d pontos) ==========\n", (int)ph_table_count);
    for (size_t i = 0; i < ph_table_count; i++) {
        const float *f = PH_TABLE[i].f;
        printf("    {\"%s\", %.1ff, {%.2ff, %.2ff, %.2ff, %.2ff, %.2ff, %.2ff, %.2ff, %.2ff}},\n",
               PH_TABLE[i].nome, PH_TABLE[i].ph, f[0], f[1], f[2], f[3], f[4], f[5], f[6], f[7]);
    }
    printf("============================================================\n\n");
}

// +1 = sobe o pH, -1 = desce, 0 = parado
static int joystick_direcao(void) {
    adc_select_input(JOY_Y_ADC);
    uint16_t v = adc_read();
    int dir = 0;
    if (v < JOY_LIMITE_BAIXO) dir = +1;
    else if (v > JOY_LIMITE_ALTO) dir = -1;
#if !JOY_CIMA_E_VALOR_BAIXO
    dir = -dir;
#endif
    return dir;
}

// Joystick escolhe o pH, B mede, A termina.
static void modo_calibracao(i2c_inst_t *i2c) {
    static int idx = 14;         // pH 7.0
    int ticks_repeticao = 0;
    bool b_antes = true, a_antes = true;

    printf("\n=== CALIBRACAO (sempre ao ligar) ===\n");
    printf("Joystick cima/baixo: escolhe o pH (0 a 14, de 0.5 em 0.5). Botao B (GPIO %d): mede e salva.\n", BTN_B_PIN);
    printf("Botao A: terminar (minimo %d pontos). Nada e gravado na flash.\n\n", CAL_MINIMO);
    tela_calibrar(i2c, idx);

    while (true) {
        // joystick: um passo na hora e repete a cada ~260 ms
        int dir = joystick_direcao();
        if (dir == 0) {
            ticks_repeticao = 0;
        } else {
            if (ticks_repeticao == 0) {
                int novo = idx + dir;
                if (novo >= 0 && novo < PH_MAX_PONTOS && novo != idx) {
                    idx = novo;
                    tela_calibrar(i2c, idx);
                }
            }
            ticks_repeticao++;
            if (ticks_repeticao >= 13) ticks_repeticao = 0;
        }

        // B: mede e guarda
        bool b = gpio_get(BTN_B_PIN);
        if (b_antes == true && b == false) {
            sleep_ms(30);
            if (gpio_get(BTN_B_PIN) == false) {
                float medias[8];
                bool sat = false;
                float ph = cal_ph_de_indice(idx);
                if (calibrar_medir(i2c, ph, medias, &sat)) {
                    calibrar_guardar(idx, medias);
                    printf(">>> pH %.1f salvo (%d pontos): F1-F8 medio = %.2f %.2f %.2f %.2f | %.2f %.2f %.2f %.2f\n\n",
                           ph, cal_pontos, medias[0], medias[1], medias[2], medias[3],
                           medias[4], medias[5], medias[6], medias[7]);
                    char buf[16];
                    snprintf(buf, sizeof(buf), "PH %.1f", ph);
                    tela_mensagem(i2c, "SALVO", buf, 3);
                    sleep_ms(1200);
                } else if (sat) {
                    printf("!!! pH %.1f nao salvo: SATURADO. Reduza a luz/ganho.\n\n", ph);
                    tela_mensagem(i2c, "SATURADO", "TENTE DE NOVO", 2);
                    sleep_ms(1500);
                } else {
                    printf("!!! pH %.1f nao salvo: leituras falharam.\n\n", ph);
                    tela_mensagem(i2c, "ERRO DE", "LEITURA", 2);
                    sleep_ms(1500);
                }
                tela_calibrar(i2c, idx);
            }
        }
        b_antes = b;

        // A: termina
        bool a = gpio_get(BTN_A_PIN);
        if (a_antes == true && a == false) {
            sleep_ms(30);
            if (gpio_get(BTN_A_PIN) == false) {
                if (cal_pontos >= CAL_MINIMO) {
                    ph_table_montar();
                    imprimir_tabela_serial();
                    return;
                }
                printf("Minimo %d pontos para terminar (voce tem %d).\n", CAL_MINIMO, cal_pontos);
                char msg[16];
                snprintf(msg, sizeof(msg), "%d PONTO(S)", CAL_MINIMO);
                tela_mensagem(i2c, "MINIMO", msg, 2);
                sleep_ms(1500);
                tela_calibrar(i2c, idx);
            }
        }
        a_antes = a;

        sleep_ms(20);
    }
}

int main() {
    stdio_init_all();
    sleep_ms(3000);

    // I2C1: OLED
    i2c_init(i2c1, 100 * 1000);
    gpio_set_function(I2C1_SDA_PIN, GPIO_FUNC_I2C);
    gpio_set_function(I2C1_SCL_PIN, GPIO_FUNC_I2C);
    gpio_pull_up(I2C1_SDA_PIN);
    gpio_pull_up(I2C1_SCL_PIN);

    // I2C0: AS7341
    i2c_init(i2c0, 100 * 1000);
    gpio_set_function(I2C0_SDA_PIN, GPIO_FUNC_I2C);
    gpio_set_function(I2C0_SCL_PIN, GPIO_FUNC_I2C);
    gpio_pull_up(I2C0_SDA_PIN);
    gpio_pull_up(I2C0_SCL_PIN);

    // Botões (pull-up: apertado = 0)
    gpio_init(BTN_A_PIN); gpio_set_dir(BTN_A_PIN, GPIO_IN); gpio_pull_up(BTN_A_PIN);
    gpio_init(BTN_B_PIN); gpio_set_dir(BTN_B_PIN, GPIO_IN); gpio_pull_up(BTN_B_PIN);

    adc_init();
    adc_gpio_init(JOY_Y_PIN);

    ssd1306_init(i2c1);

    printf("\n=== Medidor de pH (AS7341) com calibracao no inicio ===\n");
    bool sensor_ok = as7341_init(i2c0);
    printf("AS7341 (I2C0): %s\n", sensor_ok ? "detectado OK" : "NAO detectado, verifique a fiacao");
    printf("Ganho: AS7341_AGAIN=%d (0x08 = 128x)\n", AS7341_AGAIN);

    if (!sensor_ok) {
        ssd1306_clear();
        ssd1306_draw_string_centered(40, "SEM", 3);
        ssd1306_draw_string_centered(70, "SENSOR", 3);
        ssd1306_show(i2c1);
        while (true) sleep_ms(1000);
    }

    as7341_set_led(i2c0, true, 2); // LED do módulo (~8 mA)

    modo_calibracao(i2c1);
    tela_inicio(i2c1);
    printf("Aguardando botao B (GPIO %d) para medir (%d medidas por serie)...\n\n",
           BTN_B_PIN, NUM_MEDIDAS);

    bool btn_antes = true;
    bool a_antes_med = true;
    bool no_resumo = false;

    while (true) {
        // A (tela inicial ou resumo): volta à calibração, mantendo os pontos
        bool a_med = gpio_get(BTN_A_PIN);
        if (a_antes_med == true && a_med == false && (num_medidas == 0 || no_resumo)) {
            sleep_ms(30);
            if (gpio_get(BTN_A_PIN) == false) {
                printf("--- Voltando a calibracao (os %d pontos salvos continuam) ---\n", cal_pontos);
                modo_calibracao(i2c1);
                num_medidas = 0;
                no_resumo = false;
                tela_inicio(i2c1);
                printf("Aguardando botao B para medir...\n\n");
            }
        }
        a_antes_med = gpio_get(BTN_A_PIN);

        bool btn = gpio_get(BTN_B_PIN);

        if (btn_antes == true && btn == false) {
            sleep_ms(30);
            if (gpio_get(BTN_B_PIN) == false) {

                if (no_resumo) {
                    num_medidas = 0;
                    no_resumo = false;
                    printf("--- Nova serie ---\n");
                    tela_inicio(i2c1);
                } else {
                    tela_medindo(i2c1);

                    as7341_full_data_t d = {0};
                    int ok = 0;
                    bool lido = medir_media(&d, &ok, LEITURAS_MEDIDA);

                    if (lido && saturado(&d)) {
                        printf("!!! SATURADO (Clear:%u) - medida descartada.\n"
                               "    Reduza o ganho em as7341.h (AS7341_AGAIN) ou a corrente do LED.\n---\n", d.clear);
                        ssd1306_clear();
                        ssd1306_draw_string_centered(30, "SATURADO", 2);
                        ssd1306_draw_string_centered(54, "LUZ DEMAIS", 1);
                        ssd1306_draw_string_centered(100, "B: TENTAR", 1);
                        ssd1306_show(i2c1);
                    } else if (lido) {
                        float dist[PH_MAX_PONTOS];
                        float dist_min;
                        int idx = ph_reconhecer(&d, dist, &dist_min);
                        historico_idx[num_medidas] = idx;
                        num_medidas++;

                        printf("Medida %d/%d\n", num_medidas, NUM_MEDIDAS);
                        printf("AS7341 (media de %d) -> F1:%4u F2:%4u F3:%4u F4:%4u F5:%4u F6:%4u F7:%4u F8:%4u Clear:%4u NIR:%4u\n",
                               ok, d.f1, d.f2, d.f3, d.f4, d.f5, d.f6, d.f7, d.f8, d.clear, d.nir);
                        if (idx >= 0) printf(">>> pH estimado: %.1f (%s)\n", PH_TABLE[idx].ph, PH_TABLE[idx].nome);
                        else printf(">>> NAO RECONHECIDO (distancia relativa minima %.4f > limite %.4f)\n", dist_min, LIMITE_NAO_RECONHECIDO);
                        printf("    distancias:");
                        for (size_t k = 0; k < ph_table_count; k++)
                            printf(" #%d(pH%g)=%.4f", (int)k + 1, PH_TABLE[k].ph, dist[k]);
                        printf("\n---\n");

                        tela_resultado(i2c1, idx, num_medidas);

                        if (num_medidas >= NUM_MEDIDAS) {
                            sleep_ms(2500);
                            imprimir_resumo_serial();
                            tela_resumo(i2c1);
                            no_resumo = true;
                        }
                    } else {
                        printf("AS7341 -> erro/timeout de leitura\n---\n");
                        ssd1306_clear();
                        ssd1306_draw_string_centered(36, "ERRO DE", 2);
                        ssd1306_draw_string_centered(56, "LEITURA", 2);
                        ssd1306_draw_string_centered(100, "B: TENTAR", 1);
                        ssd1306_show(i2c1);
                    }
                }
            }
        }
        btn_antes = btn;
        sleep_ms(20);
    }
}
