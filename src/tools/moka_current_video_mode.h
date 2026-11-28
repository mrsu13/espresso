// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2019-2022 Fabrizio Di Vittorio.
// Изменено для Moka в 2026 г.


#pragma once


#include "moka_video_mode.h"


namespace moka
{

class current_video_mode
{

public:

    current_video_mode() = delete;

    inline static moka::video_mode get();
    inline static void set(moka::video_mode value);

private:

    /** @brief Текущий видеовыход; moka::video_mode::none, пока его не настроили. */
    static moka::video_mode _video_mode;
};

}


// Реализация

// Открытые

/**
 * @brief Возвращает текущий видеовыход.
 * @return Видеовыход; moka::video_mode::none, если он ещё не настроен.
 */
moka::video_mode moka::current_video_mode::get()
{
    return _video_mode;
}

/**
 * @brief Задаёт текущий видеовыход; его вызывает драйвер видеовыхода при настройке.
 * @param value Видеовыход.
 */
void moka::current_video_mode::set(moka::video_mode value)
{
    _video_mode = value;
}
