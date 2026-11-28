// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2019-2022 Fabrizio Di Vittorio.
// Изменено для Moka в 2026 г.


#pragma once


/**
 * @file
 * @brief Параметры развёртки VGA moka::vga::vga_timings.
 */


#include "moka_vga_vga_scan_start.h"

#include <cstdint>


namespace moka::vga
{

/**
 * @brief Параметры развёртки: разобранный модлайн.
 *
 * Их получает из строки модлайна
 * moka::vga::vga_base_controller::convert_modeline_to_timings(); готовые
 * модлайны — в moka_vga_modelines.h.
 */
struct vga_timings
{
    /** @brief Имя режима из модлайна, например «640x480@60Hz». */
    char label[22]{};

    /** @brief Частота пикселей, Гц. */
    int frequency = 0;

    /** @brief Видимая часть строки, пиксели. */
    std::int16_t h_visible_area = 0;

    /** @brief Передний гасящий интервал строки, пиксели. */
    std::int16_t h_front_porch = 0;

    /** @brief Строчный синхроимпульс, пиксели. */
    std::int16_t h_sync_pulse = 0;

    /** @brief Задний гасящий интервал строки, пиксели. */
    std::int16_t h_back_porch = 0;

    /** @brief Видимые строки кадра. */
    std::int16_t v_visible_area = 0;

    /** @brief Передний гасящий интервал кадра, строки. */
    std::int16_t v_front_porch = 0;

    /** @brief Кадровый синхроимпульс, строки. */
    std::int16_t v_sync_pulse = 0;

    /** @brief Задний гасящий интервал кадра, строки. */
    std::int16_t v_back_porch = 0;

    /** @brief Полярность строчного синхроимпульса: «+» или «-». */
    char h_sync_logic = 0;

    /** @brief Полярность кадрового синхроимпульса: «+» или «-». */
    char v_sync_logic = 0;

    /** @brief Сколько раз выводится каждая строка: 1, 2 (DoubleScan) или 4 (QuadScan). */
    std::uint8_t scan_count = 0;

    /** @brief Повторы строки: 0 — те же пиксели, 1 — чёрные (MultiScanBlank). */
    std::uint8_t multi_scan_black = 0;

    /** @brief С какого участка начинается строка в буфере DMA. */
    vga_scan_start h_starting_block = moka::vga::vga_scan_start::front_porch;
};

}
