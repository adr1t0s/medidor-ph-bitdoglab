# Esquema, montagem e configuração

## Ligação do sensor AS7341 (I2C 0 da BitDogLab V7)

| Sensor | Placa |
|---|---|
| SDA | SDA do I2C 0 (GPIO 0) |
| SCL | SCL do I2C 0 (GPIO 1) |
| Alimentação | 3V3 |
| GND | GND |

As cores dos fios variam entre cabos: siga o nome do sinal, não a cor. No nosso caso, os fios foram soldados em outra ordem para que cada sinal chegasse ao pino correto.

Já na placa: OLED no I2C 1 (GPIO 2 e 3), botão A (GPIO 5), botão B (GPIO 6) e joystick vertical (GPIO 26).

## Recipiente

| Peça | Medidas |
|---|---|
| Corpo | 32 mm de diâmetro externo, 28,5 mm interno, 40 mm de altura |
| Base | 32 mm de diâmetro, 6 mm de altura, encaixe de 28 mm |
| Tampa do sensor | 32 mm de diâmetro, 8 mm de altura, com abertura central |

## Montagem
1. Imprimir as três peças em ABS preto e pintar o fundo de branco.
2. Encaixar a base no corpo.
3. Parafusar o sensor na tampa.
4. Ligar o sensor ao I2C 0 e alimentar a placa com a bateria 18650.
5. Colocar 15 ml de amostra e 5 ml de extrato de repolho roxo e fechar com a tampa.

## Exemplos
Em aula, preparamos duas amostras como exemplo: a vermelha deu pH 2,0 (ácida) e a azul deu pH 9,5 (básica).

![Amostras](../fotos/amostras_vermelha_e_azul.jpg)
![pH 2,0](../fotos/medida_ph_2_acido.jpg)
![pH 9,5](../fotos/medida_ph_9_5_basico.jpg)
