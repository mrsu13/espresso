#pragma once


/**
 * @file
 * @brief Знакоместо экрана moka::vt::cell.
 */


#include "moka_vt_style.h"

#include <cstdint>


namespace moka::vt
{

/**
 * @brief Знакоместо экрана: код знака и вид текста, всего 4 байта.
 *
 * UTF-8 в знакоместе не хранится: разборщик собирает из байтов код знака,
 * и знакоместо получает уже код. 16 разрядов хватает, потому что все знаки
 * шрифта — в основной плоскости Unicode; знак за её пределами шрифт всё
 * равно не нарисует, и экран хранит вместо него знак замены U+FFFD. Знаков
 * двойной ширины и комбинируемых знаков в шрифте нет, так что каждый знак
 * занимает ровно одно знакоместо.
 *
 * Пустое знакоместо — пробел с видом текста по умолчанию.
 */
struct cell
{
    bool operator==(const moka::vt::cell &other) const = default;

    /** @brief Код знака Unicode из основной плоскости, U+0020 — пробел. */
    std::uint16_t code_point = 0x20;

    /** @brief Вид знака: цвета и признаки. */
    moka::vt::style style{};
};

static_assert(sizeof(moka::vt::cell) == 4, "moka::vt::cell must take 4 bytes.");

}


// Реализация

// Открытые

/**
 * @fn bool moka::vt::cell::operator==(const moka::vt::cell &other) const
 * @brief Сравнивает знакоместа: равны ли коды знаков и вид текста.
 * @param other Другое знакоместо.
 * @return @c true, если код знака и вид текста совпадают.
 */
