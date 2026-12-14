/**
 * @file moka_log_record.h
 * @brief Объявление записи журнала moka::log::record.
 */

/**
 * @file moka_log_record.cpp
 * @brief Запись журнала во флеш-памяти: как она ложится в байты и
 *        читается из них.
 */

#include "moka_log_record.h"

#include "moka_log_crc32.h"
#include "moka_log_p.h"


namespace moka::log::p
{

/** @brief Байт уровня: младшие 4 бита — уровень. */
constexpr std::uint8_t SEVERITY_MASK = 0x0F;

/** @brief Байт уровня: старший бит — запись датирована (record_header::is_dated). */
constexpr std::uint8_t DATED_FLAG = 0x80;

/** @brief Длина стёртой флеш-памяти: все биты — единицы. */
constexpr std::uint16_t ERASED_SIZE = 0xFFFF;

}


/**
 * @struct moka::log::record
 * @brief Запись журнала: заголовок и значения.
 *
 * Во флеш-памяти запись — заголовок в @c RECORD_HEADER_SIZE байтов,
 * значения и сумма CRC-32 всего, что перед ней (раздел 7.11 документа об
 * устройстве):
 *
 * | Байты | Поле |
 * |---|---|
 * | 0–1 | @c size — длина всей записи |
 * | 2 | уровень в младших 4 битах; старший бит — запись датирована |
 * | 3 | @c n_values |
 * | 4–7 | @c seq |
 * | 8–15 | @c timestamp |
 * | 16–19 | @c site |
 * | 20– | значения: у каждого — байт длины и сами байты |
 * | последние 4 | @c crc32 |
 *
 * Числа — little-endian. Длина 0xFFFF — стёртая флеш-память: за последней
 * записью сектора.
 */


// Открытые

/**
 * @brief Записывает запись в байты.
 *
 * Длину записи и число значений заголовка считает сама, а сумму — по всем
 * байтам перед ней.
 *
 * @param bytes Куда.
 * @return Длина записи, байты; 0 — запись не помещается в @p bytes, длиннее
 *         @c MAX_RECORD_SIZE или в ней больше @c MAX_VALUES значений.
 */
std::size_t moka::log::record::encode(std::span<std::uint8_t> bytes) const
{
    if (values.size() > moka::log::MAX_VALUES)
        return 0;
    std::size_t size = moka::log::RECORD_HEADER_SIZE + moka::log::RECORD_CRC_SIZE;
    for (const moka::log::value &value : values)
        size += 1 + value.size;
    if (size > moka::log::MAX_RECORD_SIZE || size > bytes.size())
        return 0;

    std::uint8_t *out = bytes.data();
    moka::log::p::store_le(out, static_cast<std::uint16_t>(size));
    out[2] = static_cast<std::uint8_t>(
        (static_cast<std::uint8_t>(header.severity) & moka::log::p::SEVERITY_MASK)
        | (header.is_dated ? moka::log::p::DATED_FLAG : 0));
    out[3] = static_cast<std::uint8_t>(values.size());
    moka::log::p::store_le(out + 4, header.seq);
    moka::log::p::store_le(out + 8, header.timestamp);
    moka::log::p::store_le(out + 16, header.site);

    std::size_t offset = moka::log::RECORD_HEADER_SIZE;
    for (const moka::log::value &value : values)
    {
        out[offset++] = value.size;
        for (std::size_t i = 0; i < value.size; ++i)
            out[offset++] = value.data[i];
    }
    moka::log::p::store_le(out + offset, moka::log::crc32(bytes.first(offset)));
    return size;
}

/**
 * @brief Читает запись из байтов.
 *
 * Значения указывают в @p bytes: запись годится, пока живут эти байты.
 *
 * @param bytes Байты записи; их может быть и больше, чем в ней.
 * @param values Куда положить значения; места — на @c MAX_VALUES.
 * @return Запись; @c erased — в начале стёртая флеш-память; @c corrupt —
 *         длина не та, сумма не сходится или значения не помещаются в
 *         запись.
 */
std::expected<moka::log::record, moka::log::record_error> moka::log::record::decode(
    std::span<const std::uint8_t> bytes, std::span<moka::log::value> values)
{
    if (bytes.size() < 2)
        return std::unexpected{moka::log::record_error::corrupt};
    const std::uint16_t size = moka::log::p::load_le<std::uint16_t>(bytes.data());
    if (size == moka::log::p::ERASED_SIZE)
        return std::unexpected{moka::log::record_error::erased};
    if (size < moka::log::RECORD_HEADER_SIZE + moka::log::RECORD_CRC_SIZE
        || size > moka::log::MAX_RECORD_SIZE || size > bytes.size())
        return std::unexpected{moka::log::record_error::corrupt};

    const std::size_t body = size - moka::log::RECORD_CRC_SIZE;
    if (moka::log::crc32(bytes.first(body))
        != moka::log::p::load_le<std::uint32_t>(bytes.data() + body))
        return std::unexpected{moka::log::record_error::corrupt};

    moka::log::record record;
    const std::uint8_t level = bytes[2];
    record.header.size = size;
    record.header.severity =
        static_cast<moka::log::severity>(level & moka::log::p::SEVERITY_MASK);
    record.header.is_dated = (level & moka::log::p::DATED_FLAG) != 0;
    record.header.n_values = bytes[3];
    record.header.seq = moka::log::p::load_le<std::uint32_t>(bytes.data() + 4);
    record.header.timestamp = moka::log::p::load_le<std::uint64_t>(bytes.data() + 8);
    record.header.site = moka::log::p::load_le<std::uint32_t>(bytes.data() + 16);
    if (record.header.n_values > values.size())
        return std::unexpected{moka::log::record_error::corrupt};

    // Значения должны занять ровно место между заголовком и суммой.
    std::size_t offset = moka::log::RECORD_HEADER_SIZE;
    for (std::size_t i = 0; i < record.header.n_values; ++i)
    {
        if (offset >= body)
            return std::unexpected{moka::log::record_error::corrupt};
        const std::uint8_t length = bytes[offset++];
        if (offset + length > body)
            return std::unexpected{moka::log::record_error::corrupt};
        values[i] = moka::log::value{.size = length, .data = bytes.data() + offset};
        offset += length;
    }
    if (offset != body)
        return std::unexpected{moka::log::record_error::corrupt};
    record.values = values.first(record.header.n_values);
    return record;
}
