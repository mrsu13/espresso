// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2019-2022 Fabrizio Di Vittorio.
// Изменено для Moka в 2026 г.


#pragma once


/**
 * @file
 * @brief Сочетание с мёртвой клавишей moka::ps2::dead_key_virtual_key_def.
 */


#include "moka_ps2_virtual_key.h"


namespace moka::ps2
{

/**
 * @brief Элемент раскладки: мёртвая клавиша, следующая за ней клавиша и получающийся знак.
 *
 * Мёртвая клавиша сама знака не даёт, а меняет следующий: например, акут и
 * затем @c vk_e дают @c vk_acute_e.
 */
struct dead_key_virtual_key_def
{
    /** @brief Нажатая перед этим мёртвая клавиша; @c vk_none завершает таблицу. */
    moka::ps2::virtual_key dead_key = moka::ps2::virtual_key::vk_none;

    /** @brief Нажатая за ней клавиша. */
    moka::ps2::virtual_key req_virtual_key = moka::ps2::virtual_key::vk_none;

    /** @brief Получающаяся виртуальная клавиша. */
    moka::ps2::virtual_key virtual_key = moka::ps2::virtual_key::vk_none;
};

}
