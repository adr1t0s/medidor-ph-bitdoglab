cmake_minimum_required(VERSION 3.13)

set(PICO_BOARD pico2)

include(pico_sdk_import.cmake)

project(medidor_ph C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

pico_sdk_init()

add_executable(medidor_ph
    src/main.c
    src/as7341.c
    src/ssd1306.c
)

target_link_libraries(medidor_ph
    pico_stdlib
    hardware_i2c
    hardware_adc
)

# Saída por USB (monitor serial)
pico_enable_stdio_usb(medidor_ph 1)
pico_enable_stdio_uart(medidor_ph 0)

pico_add_extra_outputs(medidor_ph)
