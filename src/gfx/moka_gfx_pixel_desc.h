// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2019-2022 Fabrizio Di Vittorio.
// Изменено для Moka в 2026 г.


#pragma once


/**
 * @file
 * @brief Пиксель с цветом moka::gfx::pixel_desc.
 */


#include "moka_gfx_point.h"
#include "moka_gfx_rgb888.h"

#include <esp_attr.h>


namespace moka::gfx
{

/**
 * @brief Пиксель: положение и цвет — параметр примитива рисования точки.
 *
 * Структура упакована, потому что входит в примитив рисования
 * @c moka::gfx::primitive.
 */
struct pixel_desc
{
    /** @brief Положение относительно начала координат холста. */
    point pos{};

    /** @brief Цвет пикселя. */
    rgb888 color{};
} PACKED_ATTR;

}
