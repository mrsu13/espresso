// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2019-2022 Fabrizio Di Vittorio.
// Изменено для Moka в 2026 г.


/**
 * @file moka_core_usage.h
 * @brief Объявление выбора ядра для нагруженных задач moka::core_usage.
 */

/**
 * @file moka_core_usage.cpp
 * @brief Самое загруженное ядро по умолчанию — ядро видеовывода.
 */

#include "moka_core_usage.h"

#include "moka_tools.h"


/**
 * @class moka::core_usage
 * @brief Помогает выбрать ядро для задач и прерываний, нагружающих процессор.
 *
 * Хранит самое загруженное ядро — по умолчанию ядро видеовывода
 * moka::VIDEO_TASKS_CORE — и подсказывает другое, менее загруженное. На
 * ядре видеовывода работает обработчик прерывания VGA, который готовит
 * строки развёртки; задача примитивов контроллера VGA и обработчик
 * прерывания звука идут на другое ядро:
 * @code
 * xTaskCreatePinnedToCore(task, "", stack_size, arg, priority, &handle,
 *                         moka::core_usage::quiet_core());
 * @endcode
 *
 * Все методы статические, объект создать нельзя.
 */


int moka::core_usage::_busiest_core = moka::VIDEO_TASKS_CORE;
