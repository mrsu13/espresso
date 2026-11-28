// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2019-2022 Fabrizio Di Vittorio.
// Изменено для Moka в 2026 г.


#pragma once


/**
 * @file
 * @brief Кодовая страница moka::ps2::code_page.
 */


#include "moka_ps2_virtual_key_ascii.h"

#include <cstdint>


namespace moka::ps2
{

/**
 * @brief Кодовая страница: номер и таблица перевода знаков за пределами ASCII.
 *
 * Готовые страницы — @c moka::ps2::CODE_PAGE_437 и @c moka::ps2::CODE_PAGE_1252;
 * клавиатура выбирает страницу moka::ps2::keyboard::set_code_page().
 */
struct code_page
{
    /** @brief Номер кодовой страницы, например 437. */
    std::uint16_t codepage = 0;

    /** @brief Таблица перевода; последний элемент — @c vk_none. */
    const virtual_key_ascii *conv_table = nullptr;
};

}
