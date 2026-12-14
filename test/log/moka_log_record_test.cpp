/**
 * @file moka_log_record_test.cpp
 * @brief Проверки суммы CRC-32, записи и заголовка сектора журнала в
 *        байтах.
 */

#include "moka_log_tests.h"

#include "moka_log_crc32.h"
#include "moka_log_record.h"
#include "moka_log_sector_header.h"
#include "moka_log_value_writer.h"

#include <array>
#include <cstdint>
#include <cstring>
#include <expected>
#include <optional>
#include <span>
#include <string_view>


/**
 * @brief Проверяет сумму, запись и заголовок сектора.
 * @param context Счёт проверок.
 */
void moka::log::test::record_tests(moka::test::context &context)
{
    context.set_case("crc32");
    const std::string_view check = "123456789";
    MOKA_CHECK(context,
               moka::log::crc32(std::span<const std::uint8_t>{
                   reinterpret_cast<const std::uint8_t *>(check.data()), check.size()})
                   == 0xCBF43926U);
    MOKA_CHECK(context, moka::log::crc32({}) == 0);

    // Запись с двумя числами — 34 байта, как в документе об устройстве.
    context.set_case("record round trip");
    moka::log::value_writer writer;
    writer.add(42);
    writer.add(-7);
    moka::log::record record;
    record.header.seq = 0x01020304U;
    record.header.timestamp = 0x0102030405060708ULL;
    record.header.severity = moka::log::severity::warning;
    record.header.is_dated = true;
    record.header.site = 0x3F401234U;
    record.values = writer.values();
    std::array<std::uint8_t, moka::log::MAX_RECORD_SIZE> bytes{};
    bytes.fill(0xFF);
    const std::size_t size = record.encode(bytes);
    MOKA_CHECK_EQUAL(context, static_cast<long long>(size), 34);
    MOKA_CHECK_EQUAL(context, bytes[0], 34);
    MOKA_CHECK_EQUAL(context, bytes[1], 0);
    MOKA_CHECK_EQUAL(context, bytes[2], 0x84);
    MOKA_CHECK_EQUAL(context, bytes[3], 2);

    std::array<moka::log::value, moka::log::MAX_VALUES> values{};
    const std::expected<moka::log::record, moka::log::record_error> decoded =
        moka::log::record::decode(bytes, values);
    MOKA_CHECK(context, decoded.has_value());
    if (decoded)
    {
        MOKA_CHECK_EQUAL(context, decoded->header.size, 34);
        MOKA_CHECK(context, decoded->header.seq == 0x01020304U);
        MOKA_CHECK(context, decoded->header.timestamp == 0x0102030405060708ULL);
        MOKA_CHECK(context, decoded->header.severity == moka::log::severity::warning);
        MOKA_CHECK(context, decoded->header.is_dated);
        MOKA_CHECK(context, decoded->header.site == 0x3F401234U);
        MOKA_CHECK_EQUAL(context, decoded->header.n_values, 2);
        MOKA_CHECK_EQUAL(context, static_cast<long long>(decoded->values.size()), 2);
        MOKA_CHECK_EQUAL(context, decoded->values[0].size, 4);
        MOKA_CHECK_EQUAL(context, decoded->values[1].data[0], 0xF9);
    }

    context.set_case("record undated");
    record.header.is_dated = false;
    record.header.severity = moka::log::severity::debug;
    MOKA_CHECK_EQUAL(context, static_cast<long long>(record.encode(bytes)), 34);
    const std::expected<moka::log::record, moka::log::record_error> undated =
        moka::log::record::decode(bytes, values);
    MOKA_CHECK(context, undated && !undated->header.is_dated
                            && undated->header.severity == moka::log::severity::debug);

    context.set_case("record erased");
    std::array<std::uint8_t, moka::log::MAX_RECORD_SIZE> erased{};
    erased.fill(0xFF);
    const std::expected<moka::log::record, moka::log::record_error> none =
        moka::log::record::decode(erased, values);
    MOKA_CHECK(context, !none && none.error() == moka::log::record_error::erased);

    context.set_case("record corrupt");
    MOKA_CHECK_EQUAL(context, static_cast<long long>(record.encode(bytes)), 34);
    bytes[10] ^= 0x01;
    const std::expected<moka::log::record, moka::log::record_error> bad =
        moka::log::record::decode(bytes, values);
    MOKA_CHECK(context, !bad && bad.error() == moka::log::record_error::corrupt);
    bytes[10] ^= 0x01;
    MOKA_CHECK(context, moka::log::record::decode(bytes, values).has_value());
    MOKA_CHECK(context, !moka::log::record::decode(std::span{bytes}.first(33), values));
    std::array<std::uint8_t, 2> tiny{5, 0};
    MOKA_CHECK(context, !moka::log::record::decode(tiny, values));
    std::array<moka::log::value, 1> few{};
    MOKA_CHECK(context, !moka::log::record::decode(bytes, few));

    context.set_case("record too big");
    std::array<std::uint8_t, 33> small{};
    MOKA_CHECK_EQUAL(context, static_cast<long long>(record.encode(small)), 0);
    std::array<std::uint8_t, 200> blob{};
    const std::array<moka::log::value, 2> huge{
        moka::log::value{.size = 200, .data = blob.data()},
        moka::log::value{.size = 40, .data = blob.data()}};
    record.values = huge;
    MOKA_CHECK_EQUAL(context, static_cast<long long>(record.encode(bytes)), 0);
    std::array<moka::log::value, moka::log::MAX_VALUES + 1> many{};
    record.values = many;
    MOKA_CHECK_EQUAL(context, static_cast<long long>(record.encode(bytes)), 0);

    context.set_case("sector header");
    std::array<std::uint8_t, moka::log::SECTOR_HEADER_SIZE> header{};
    moka::log::sector_header{.build = 0x7C41E0B2U, .number = 7}.encode(header);
    MOKA_CHECK(context, std::memcmp(header.data(), "MLOG", 4) == 0);
    const std::optional<moka::log::sector_header> read = moka::log::sector_header::decode(header);
    MOKA_CHECK(context, read && read->build == 0x7C41E0B2U && read->number == 7);
    header[13] ^= 0x10;
    MOKA_CHECK(context, !moka::log::sector_header::decode(header));
    header[13] ^= 0x10;
    header[4] = moka::log::FORMAT_VERSION + 1;
    MOKA_CHECK(context, !moka::log::sector_header::decode(header));
    header.fill(0xFF);
    MOKA_CHECK(context, !moka::log::sector_header::decode(header));
    MOKA_CHECK(context, !moka::log::sector_header::decode(std::span{header}.first(19)));
}
