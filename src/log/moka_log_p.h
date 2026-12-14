#pragma once


/**
 * @file
 * @brief Закрытые помощники журнала moka::log: числа little-endian в байтах,
 *        буква уровня, время от запуска.
 *
 * Закрытый заголовок модуля: его включают файлы moka::log, которые пишут и
 * читают записи, значения и заголовки секторов и выводят записи. Числа во
 * флеш-памяти — в порядке байтов ESP32, little-endian, и на ПК, где
 * проверяется журнал, они читаются так же.
 */


#include "moka_log_severity.h"

#include <array>
#include <cinttypes>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>


namespace moka::log::p
{

template<std::unsigned_integral T>
inline void store_le(std::uint8_t *bytes, T value);

template<std::unsigned_integral T>
inline T load_le(const std::uint8_t *bytes);

inline char severity_letter(moka::log::severity severity);
inline void append_elapsed(std::uint64_t elapsed, std::string &text);

}


// Реализация

/**
 * @brief Записывает число в байты, младший байт первым.
 * @tparam T Беззнаковый целый тип.
 * @param bytes Куда; @c sizeof(T) байтов.
 * @param value Число.
 */
template<std::unsigned_integral T>
void moka::log::p::store_le(std::uint8_t *bytes, T value)
{
    for (std::size_t i = 0; i < sizeof(T); ++i)
        bytes[i] = static_cast<std::uint8_t>(value >> (8 * i));
}

/**
 * @brief Читает число из байтов, младший байт первым.
 * @tparam T Беззнаковый целый тип.
 * @param bytes Откуда; @c sizeof(T) байтов.
 * @return Число.
 */
template<std::unsigned_integral T>
T moka::log::p::load_le(const std::uint8_t *bytes)
{
    T value = 0;
    for (std::size_t i = 0; i < sizeof(T); ++i)
        value |= static_cast<T>(static_cast<T>(bytes[i]) << (8 * i));
    return value;
}

/**
 * @brief Возвращает букву уровня — как у журнала ESP-IDF.
 * @param severity Уровень.
 * @return @c E, @c W, @c I или @c D; @c ? — уровня такого нет.
 */
char moka::log::p::severity_letter(moka::log::severity severity)
{
    switch (severity)
    {
    case moka::log::severity::error:
        return 'E';
    case moka::log::severity::warning:
        return 'W';
    case moka::log::severity::info:
        return 'I';
    case moka::log::severity::debug:
        return 'D';
    }
    return '?';
}

/**
 * @brief Дописывает к тексту время от запуска: часы, минуты, секунды и
 *        миллисекунды со знаком @c + впереди.
 * @param elapsed Микросекунды.
 * @param text Текст.
 */
void moka::log::p::append_elapsed(std::uint64_t elapsed, std::string &text)
{
    const std::uint64_t ms = elapsed / 1000;
    std::array<char, 32> buffer{};
    std::snprintf(buffer.data(), buffer.size(), "+%02" PRIu64 ":%02u:%02u.%03u", ms / 3600000,
                  static_cast<unsigned>(ms / 60000 % 60), static_cast<unsigned>(ms / 1000 % 60),
                  static_cast<unsigned>(ms % 1000));
    text += buffer.data();
}
