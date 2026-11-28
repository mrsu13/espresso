// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2019-2022 Fabrizio Di Vittorio.
// Изменено для Moka в 2026 г.


#pragma once


#include "moka_tools.h"

#include <driver/gpio.h>
#if __has_include(<esp32/rom/lldesc.h>)
#   include <esp32/rom/lldesc.h>
#else
#   include <rom/lldesc.h>
#endif

#include <cstdint>


namespace moka::vga
{

class gpio_stream
{

public:

    void begin();
    void begin(bool div_1_on_gpio0, gpio_num_t div2 = moka::GPIO_UNUSED,
               gpio_num_t div4 = moka::GPIO_UNUSED, gpio_num_t div8 = moka::GPIO_UNUSED,
               gpio_num_t div16 = moka::GPIO_UNUSED, gpio_num_t div32 = moka::GPIO_UNUSED,
               gpio_num_t div64 = moka::GPIO_UNUSED, gpio_num_t div128 = moka::GPIO_UNUSED,
               gpio_num_t div256 = moka::GPIO_UNUSED);
    void end();

    void play(int freq, lldesc_t volatile *dma_buffers = nullptr);
    void stop();

private:

    void setup_clock(int freq);
    void free_buffers();
    static void setup_gpio(gpio_num_t gpio, int bit, gpio_mode_t mode);

    /** @brief Запущены ли модуль I2S1 и его DMA. */
    bool _dma_started = false;

    /** @brief Дескриптор DMA потока делителей частоты; @c nullptr, пока поток не создан. */
    volatile lldesc_t *_dma_buffer = nullptr;

    /** @brief Данные потока делителей частоты: байты от 0 до 255. */
    volatile std::uint8_t *_dma_data = nullptr;
};

}
