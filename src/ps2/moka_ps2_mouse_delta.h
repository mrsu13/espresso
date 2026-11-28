// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2019-2022 Fabrizio Di Vittorio.
// Изменено для Moka в 2026 г.


#pragma once


/**
 * @file
 * @brief Перемещение мыши moka::ps2::mouse_delta.
 */


#include "moka_ps2_mouse_buttons.h"

#include <cstdint>


namespace moka::ps2
{

/**
 * @brief Перемещение мыши с прошлого пакета и состояние кнопок.
 *
 * Так moka::ps2::mouse::get_next_delta() расшифровывает пакет мыши.
 */
struct mouse_delta
{
    /** @brief Перемещение по горизонтали; вправо — положительное. */
    std::int16_t delta_x = 0;

    /** @brief Перемещение по вертикали; вверх — положительное. */
    std::int16_t delta_y = 0;

    /** @brief Поворот колеса; вниз — положительный. */
    std::int8_t delta_z = 0;

    /** @brief Кнопки. */
    mouse_buttons buttons{};

    /** @brief Переполнение счётчика перемещения по горизонтали: мышь двигалась слишком быстро. */
    std::uint8_t overflow_x : 1 = 0;

    /** @brief Переполнение счётчика перемещения по вертикали: мышь двигалась слишком быстро. */
    std::uint8_t overflow_y : 1 = 0;
};

}
