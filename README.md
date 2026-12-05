# Medidor de pH colorimétrico (AS7341 + OLED) — BitDogLab V7

Mede o pH pela cor de uma amostra com repolho roxo. Sensor AS7341 (8 canais F1–F8) e tela OLED 128x128. Textos do OLED e do monitor serial em português.

## Montagem

- Recipiente fechado de ABS preto, com o fundo pintado de branco.
- 15 ml de amostra + 5 ml de extrato de repolho.
- LED do módulo ligado, ganho 128x (`AS7341_AGAIN 0x08` em `as7341.h`).

## Compilar

1. VS Code com a extensão Raspberry Pi Pico: *Import Project* e escolher esta pasta.
2. Placa Pico 2. Compilar.
3. Gravar `build/medidor_ph.uf2` na placa.

## Uso

**Calibrar (sempre ao ligar):**
1. Joystick cima/baixo: escolhe o pH (0 a 14, de 0.5 em 0.5).
2. Coloque a amostra desse pH e aperte **B**: faz 20 leituras e salva esse pH. Se repetir um pH, ele substitui o anterior.
3. Repita com outros pH. **A** termina (mínimo 1 ponto).

**Medir:**
- **B** mede (8 leituras). Cada série tem 5 medidas e termina com um resumo e a média.
- Na tela inicial ou no resumo, **A** volta à calibração e **os pontos salvos continuam**. Para começar do zero, reinicie a placa.
- A calibração fica só na RAM: nada é gravado na flash.

## Como decide o pH

Compara as contagens brutas F1–F8 com as de cada pH calibrado e escolhe a mais próxima. Não normaliza: com o recipiente fechado e o fundo branco a luz é constante, e a intensidade também informa.

- Se a amostra estiver mais longe que `LIMITE_NAO_RECONHECIDO` (0.08) de todas as linhas, mostra **NAO RECONHECIDO**. Essa medida não entra na média e no resumo aparece como `?`.
- É um valor inicial, ainda sem validação com fitas. Se rejeitar demais, aumente; se aceitar demais, diminua.
- O serial mostra a distância a cada linha em cada medida.
- Medida saturada (contagens ≥ 30000) é descartada.

## Importante

- Depois de calibrar, não mexa no recipiente, no nível do líquido nem na luz. Se mexer, recalibre.
- Calibre com pH bem separados (por exemplo 2, 4.5, 7 e 9.5). Com repolho, pH vizinhos (como 2 e 2.5) quase não se distinguem.
- Se ao subir o joystick o pH descer, troque `JOY_CIMA_E_VALOR_BAIXO` para 0 em `main.c`.

## Ajustes em `main.c`

| Constante | O que faz |
|---|---|
| `NUM_MEDIDAS` | Medidas por série (5) |
| `LEITURAS_MEDIDA` | Leituras por medida (8) |
| `CAL_LEITURAS` | Leituras por ponto de calibração (20) |
| `LIMITE_NAO_RECONHECIDO` | Limite para "não reconhecido" (0.08) |
| `CAL_MINIMO` | Pontos mínimos para terminar a calibração (1) |
