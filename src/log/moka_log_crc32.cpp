/**
 * @file moka_log_crc32.h
 * @brief Объявление суммы CRC-32 журнала moka::log::crc32().
 */

/**
 * @file moka_log_crc32.cpp
 * @brief Сумма CRC-32 записей и заголовков секторов журнала.
 */

#include "moka_log_crc32.h"


namespace moka::log::p
{

/** @brief Многочлен CRC-32 (IEEE 802.3) в обратном порядке битов. */
constexpr std::uint32_t CRC32_POLYNOMIAL = 0xEDB88320U;

}


/**
 * @brief Считает сумму CRC-32 — ту же, что zlib и Ethernet: многочлен
 *        IEEE 802.3, начальное значение и итог инвертируются.
 *
 * Сумма считается по битам, без таблицы: записи журнала короткие, а
 * таблица заняла бы 1 КБ. Одна и та же сумма считается и на плате, и на
 * ПК, где проверяется журнал.
 *
 * @param bytes Байты.
 * @return Сумма; у строки @c "123456789" — 0xCBF43926.
 */
std::uint32_t moka::log::crc32(std::span<const std::uint8_t> bytes)
{
    std::uint32_t crc = 0xFFFFFFFFU;
    for (const std::uint8_t byte : bytes)
    {
        crc ^= byte;
        for (int bit = 0; bit < 8; ++bit)
            crc = (crc & 1U) ? (crc >> 1) ^ moka::log::p::CRC32_POLYNOMIAL : crc >> 1;
    }
    return ~crc;
}
