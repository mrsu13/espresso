/**
 * @file moka_log_sector_header.h
 * @brief Объявление заголовка сектора журнала moka::log::sector_header.
 */

/**
 * @file moka_log_sector_header.cpp
 * @brief Заголовок сектора журнала: как он ложится в байты и читается из
 *        них.
 */

#include "moka_log_sector_header.h"

#include "moka_log_crc32.h"
#include "moka_log_p.h"

#include <algorithm>


/**
 * @struct moka::log::sector_header
 * @brief Заголовок сектора журнала: чей журнал и какой по счёту сектор.
 *
 * Каждый сектор журнала начинается заголовком (раздел 7.11 документа об
 * устройстве):
 *
 * | Байты | Поле |
 * |---|---|
 * | 0–3 | @c SECTOR_MAGIC — @c MLOG |
 * | 4 | @c FORMAT_VERSION |
 * | 5–7 | нули |
 * | 8–11 | @c build |
 * | 12–15 | @c number |
 * | 16–19 | сумма CRC-32 байтов 0–15 |
 *
 * Числа — little-endian. Сектор, заголовок которого не читается, —
 * стёртый или недописанный, — в журнал не входит.
 */


// Открытые

/**
 * @brief Записывает заголовок в байты.
 * @param bytes Куда.
 */
void moka::log::sector_header::encode(
    std::span<std::uint8_t, moka::log::SECTOR_HEADER_SIZE> bytes) const
{
    std::fill(bytes.begin(), bytes.end(), 0);
    moka::log::p::store_le(bytes.data(), moka::log::SECTOR_MAGIC);
    bytes[4] = moka::log::FORMAT_VERSION;
    moka::log::p::store_le(bytes.data() + 8, build);
    moka::log::p::store_le(bytes.data() + 12, number);
    moka::log::p::store_le(bytes.data() + 16,
                           moka::log::crc32(std::span<const std::uint8_t>{bytes}.first(16)));
}

/**
 * @brief Читает заголовок из байтов.
 * @param bytes Байты; нужно не меньше @c SECTOR_HEADER_SIZE.
 * @return Заголовок или пусто — это не заголовок сектора журнала этой
 *         версии: стёртая флеш-память, чужие данные или испорченный
 *         заголовок.
 */
std::optional<moka::log::sector_header> moka::log::sector_header::decode(
    std::span<const std::uint8_t> bytes)
{
    if (bytes.size() < moka::log::SECTOR_HEADER_SIZE
        || moka::log::p::load_le<std::uint32_t>(bytes.data()) != moka::log::SECTOR_MAGIC
        || bytes[4] != moka::log::FORMAT_VERSION
        || moka::log::crc32(bytes.first(16))
               != moka::log::p::load_le<std::uint32_t>(bytes.data() + 16))
        return std::nullopt;
    return moka::log::sector_header{
        .build = moka::log::p::load_le<std::uint32_t>(bytes.data() + 8),
        .number = moka::log::p::load_le<std::uint32_t>(bytes.data() + 12)};
}
