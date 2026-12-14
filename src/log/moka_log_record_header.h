#pragma once

#include "moka_log_severity.h"

#include <cstddef>
#include <cstdint>


namespace moka::log
{

/** @brief Заголовок записи во флеш-памяти, байты. */
constexpr std::size_t RECORD_HEADER_SIZE = 20;

/** @brief Сумма CRC-32 в конце записи, байты. */
constexpr std::size_t RECORD_CRC_SIZE = 4;

/** @brief Самая длинная запись — заголовок, значения и сумма, байты. */
constexpr std::size_t MAX_RECORD_SIZE = 256;

/** @brief Больше значений запись не берёт. */
constexpr std::size_t MAX_VALUES = 16;

/**
 * @brief Заголовок записи журнала.
 *
 * Во флеш-памяти он занимает @c RECORD_HEADER_SIZE байтов
 * (moka::log::record::encode()); поля там переставлены так, чтобы в
 * записи не было пустот.
 */
struct record_header
{
    /** @brief Номер записи: у каждой следующей на 1 больше. */
    std::uint32_t seq = 0;

    /** @brief Длина всей записи — заголовка, значений и суммы, байты. */
    std::uint16_t size = 0;

    /**
     * @brief Время записи, микросекунды от 2026-01-01 00:00 UTC
     *        (moka::log::timeline).
     */
    std::uint64_t timestamp = 0;

    /** @brief Уровень сообщения. */
    moka::log::severity severity = moka::log::severity::info;

    /**
     * @brief Плата знала время, когда делала запись: @c timestamp —
     *        настоящее время; иначе — время журнала, которое продолжает
     *        прежние записи.
     */
    bool is_dated = false;

    /** @brief Номер описателя вызова (moka::log::site): его адрес. */
    std::uint32_t site = 0;

    /** @brief Сколько значений в записи. */
    std::uint8_t n_values = 0;
};

}
