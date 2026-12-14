#pragma once

#include <cstdint>


namespace moka::log
{

/**
 * @brief Значение записи журнала: аргумент строки формата в байтах.
 *
 * Целые и указатели — 4 или 8 байтов, вещественные — 8 байтов @c double,
 * строки — их байты без нулевого байта (moka::log::value_writer).
 * Значение не владеет байтами: они лежат в буфере того, кто записал или
 * прочитал запись.
 */
struct value
{
    /** @brief Длина значения, байты. */
    std::uint8_t size = 0;

    /** @brief Байты значения, little-endian. */
    const std::uint8_t *data = nullptr;
};

}
