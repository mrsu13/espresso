// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2019-2022 Fabrizio Di Vittorio.
// Изменено для Moka в 2026 г.


#pragma once


/**
 * @file
 * @brief Многоугольник для рисования moka::gfx::path.
 */


#include "moka_gfx_point.h"

#include <esp_attr.h>


namespace moka::gfx
{

/**
 * @brief Замкнутый многоугольник — параметр примитивов рисования и заливки пути.
 *
 * Последняя вершина соединяется с первой. Структура упакована, потому что
 * входит в примитив рисования @c moka::gfx::primitive.
 */
struct path
{
    /**
     * @brief Вершины многоугольника.
     *
     * Контроллер дисплея копирует небольшие пути в свой пул памяти, чтобы
     * вызывающему не нужно было хранить вершины до рисования; тогда
     * @c free_points равно @c true.
     */
    const point *points = nullptr;

    /** @brief Число вершин. */
    int points_count = 0;

    /** @brief Освободить ли вершины в пуле контроллера после рисования. */
    bool free_points = false;
} PACKED_ATTR;

}
