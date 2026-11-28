// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2019-2022 Fabrizio Di Vittorio.
// Изменено для Moka в 2026 г.


/**
 * @file moka_current_video_mode.h
 * @brief Объявление текущего видеовыхода moka::current_video_mode.
 */

/**
 * @file moka_current_video_mode.cpp
 * @brief Текущий видеовыход до настройки драйвера.
 */

#include "moka_current_video_mode.h"


/**
 * @class moka::current_video_mode
 * @brief Хранит вид текущего видеовыхода.
 *
 * Драйвер видеовыхода задаёт его при настройке: moka::vga::vga_base_controller
 * задаёт moka::video_mode::vga. Другие модули узнают по нему, какой
 * видеовыход работает: генератор звука со способом вывода
 * moka::sound::sound_gen_method::automatic выбирает для композитного
 * видеовыхода сигма-дельта-модулятор, для остальных — ЦАП.
 *
 * Все методы статические, объект создать нельзя.
 */


moka::video_mode moka::current_video_mode::_video_mode = moka::video_mode::none;
