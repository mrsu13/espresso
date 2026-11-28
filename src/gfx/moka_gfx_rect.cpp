// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2019-2022 Fabrizio Di Vittorio.
// Изменено для Moka в 2026 г.


/**
 * @file moka_gfx_rect.h
 * @brief Объявление прямоугольника moka::gfx::rect.
 */

/**
 * @file moka_gfx_rect.cpp
 * @brief Прямоугольник: объединение и пересечение.
 */

#include "moka_gfx_rect.h"

#include <esp_attr.h>

#include <algorithm>


#pragma GCC optimize("O2")


/**
 * @class moka::gfx::rect
 * @brief Прямоугольник, заданный левым верхним и правым нижним углами.
 *
 * Обе границы входят в прямоугольник: ширина равна @c x2 − @c x1 + 1, и
 * прямоугольник (0, 0, 0, 0) — это один пиксель. Прямоугольник с
 * @c x2 < @c x1 или @c y2 < @c y1 пуст; такой получается, например, при
 * пересечении непересекающихся прямоугольников. Структура упакована,
 * потому что входит в примитив рисования @c moka::gfx::primitive.
 *
 * Объединение (merge()) и пересечение (intersection()) лежат в IRAM: ими
 * пользуется рисование в обработчике прерывания кадровой развёртки.
 */


// Открытые

/**
 * @brief Возвращает пересечение прямоугольников.
 *
 * Границы пересечения — бо́льшие из левых и верхних и меньшие из правых и
 * нижних границ. Если прямоугольники не пересекаются, результат пуст
 * (правая граница левее левой или нижняя выше верхней).
 *
 * @param rect Второй прямоугольник.
 * @return Общая часть прямоугольников.
 */
moka::gfx::rect IRAM_ATTR moka::gfx::rect::intersection(const rect &rect) const
{
    return moka::gfx::rect(std::max(x1, rect.x1), std::max(y1, rect.y1), std::min(x2, rect.x2),
                           std::min(y2, rect.y2));
}

/**
 * @brief Возвращает наименьший прямоугольник, содержащий оба.
 *
 * Так копится область экрана, которую изменили примитивы рисования.
 *
 * @param rect Второй прямоугольник.
 * @return Объединяющий прямоугольник.
 */
moka::gfx::rect IRAM_ATTR moka::gfx::rect::merge(const rect &rect) const
{
    return moka::gfx::rect(std::min(rect.x1, x1), std::min(rect.y1, y1), std::max(rect.x2, x2),
                           std::max(rect.y2, y2));
}
