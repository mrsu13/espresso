#pragma once


namespace moka::clock
{

/** @brief Откуда плата знает время (moka::clock::service::source()). */
enum class source
{
    /** @brief Не знает: питание включили, а сервер времени ещё не ответил. */
    unknown,

    /** @brief Часы пережили программный перезапуск. */
    kept,

    /** @brief От сервера времени (SNTP). */
    sntp,

    /** @brief Задано словом @c clock! оболочки. */
    word,
};

}
