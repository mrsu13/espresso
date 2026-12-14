#pragma once

#include "moka_log_p.h"
#include "moka_log_record_header.h"
#include "moka_log_value.h"
#include "moka_non_copyable.h"

#include <array>
#include <bit>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <span>


namespace moka::log
{

/** @brief Место под значения в записи: без заголовка и суммы, байты. */
constexpr std::size_t VALUES_ROOM =
    moka::log::MAX_RECORD_SIZE - moka::log::RECORD_HEADER_SIZE - moka::log::RECORD_CRC_SIZE;

class value_writer : moka::non_copyable
{

public:

    value_writer();

    template<typename T>
        requires std::integral<T> || std::floating_point<T>
    void add(T number);

    void add(const char *text);
    void add(const void *pointer);

    std::span<const moka::log::value> values() const;

private:

    void add_bytes(const std::uint8_t *bytes, std::size_t size, bool may_cut);

    /** @brief Байты значений. */
    std::array<std::uint8_t, moka::log::VALUES_ROOM> _bytes;

    /** @brief Значения; указывают в @c _bytes. */
    std::array<moka::log::value, moka::log::MAX_VALUES> _values;

    /** @brief Сколько места в записи значения уже заняли — с байтами длины. */
    std::size_t _used;

    /** @brief Сколько значений добавлено. */
    std::size_t _count;
};

}


// Реализация

// Открытые

/**
 * @brief Добавляет число, как аргумент @c printf.
 *
 * Целое — 4 байта, а если тип длиннее, — 8; короткое целое становится
 * 32-разрядным: знаковое — со знаком, беззнаковое — с нулями.
 * Вещественное число — 8 байтов @c double. Как читать байты, скажет
 * строка формата (moka::log::render_message()).
 *
 * @tparam T Целый или вещественный тип.
 * @param number Число.
 */
template<typename T>
    requires std::integral<T> || std::floating_point<T>
void moka::log::value_writer::add(T number)
{
    std::array<std::uint8_t, 8> bytes{};
    if constexpr (std::floating_point<T>)
    {
        moka::log::p::store_le(bytes.data(),
                               std::bit_cast<std::uint64_t>(static_cast<double>(number)));
        add_bytes(bytes.data(), bytes.size(), false);
    }
    else if constexpr (sizeof(T) <= 4)
    {
        const std::uint32_t bits = std::signed_integral<T>
            ? static_cast<std::uint32_t>(static_cast<std::int32_t>(number))
            : static_cast<std::uint32_t>(number);
        moka::log::p::store_le(bytes.data(), bits);
        add_bytes(bytes.data(), 4, false);
    }
    else
    {
        moka::log::p::store_le(bytes.data(), static_cast<std::uint64_t>(number));
        add_bytes(bytes.data(), 8, false);
    }
}
