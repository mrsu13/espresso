/**
 * @file moka_clock_local_time_test.cpp
 * @brief Проверки местного времени moka::clock::local_time.
 */

#include "moka_clock_tests.h"

#include "moka_clock_local_time.h"

#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <optional>
#include <string>


namespace moka::clock::test::p
{

/**
 * @brief Задаёт часовой пояс библиотеке C, как moka::clock::service.
 * @param zone Пояс в виде POSIX TZ.
 */
void set_zone(const char *zone)
{
    setenv("TZ", zone, 1);
    tzset();
}

/**
 * @brief Выводит время строкой.
 * @param unix_us Время Unix, микросекунды.
 * @param with_date С датой.
 * @return Строка.
 */
std::string format(std::int64_t unix_us, bool with_date)
{
    std::string text;
    moka::clock::local_time::format(unix_us, with_date, text);
    return text;
}

}


/**
 * @brief Проверяет местное время.
 * @param context Счёт проверок.
 */
void moka::clock::test::local_time_tests(moka::test::context &context)
{
    // 2026-12-14 15:30 в Москве — 12:30 UTC.
    moka::clock::test::p::set_zone("MSK-3");
    context.set_case("local time parse");
    const std::optional<std::int64_t> time = moka::clock::local_time::parse("2026-12-14 15:30");
    MOKA_CHECK(context, time.has_value());
    MOKA_CHECK_EQUAL(context, time.value_or(0), 1797251400LL);
    MOKA_CHECK_EQUAL(context, moka::clock::local_time::parse("2026-12-14 15:30:05").value_or(0),
                     1797251405LL);
    MOKA_CHECK_EQUAL(context, moka::clock::local_time::parse("2026-01-01 03:00").value_or(0),
                     1767225600LL);

    context.set_case("local time parse rejects");
    MOKA_CHECK(context, !moka::clock::local_time::parse("2026-02-30 10:00"));
    MOKA_CHECK(context, !moka::clock::local_time::parse("2025-12-31 23:59"));
    MOKA_CHECK(context, !moka::clock::local_time::parse("2100-01-01 00:00"));
    MOKA_CHECK(context, !moka::clock::local_time::parse("2026-1-01 10:00"));
    MOKA_CHECK(context, !moka::clock::local_time::parse("2026-12-14 24:00"));
    MOKA_CHECK(context, !moka::clock::local_time::parse("2026-12-14 15:60"));
    MOKA_CHECK(context, !moka::clock::local_time::parse("2026-12-14 15:30:60"));
    MOKA_CHECK(context, !moka::clock::local_time::parse("2026-12-14 15:30 "));
    MOKA_CHECK(context, !moka::clock::local_time::parse("2026-12-14T15:30"));
    MOKA_CHECK(context, !moka::clock::local_time::parse("2026-12-14"));
    MOKA_CHECK(context, !moka::clock::local_time::parse(""));

    context.set_case("local time format");
    MOKA_CHECK_EQUAL(context, moka::clock::test::p::format(1797251400LL * 1000000 + 481000, true),
                     std::string{"2026-12-14 15:30:00.481"});
    MOKA_CHECK_EQUAL(context, moka::clock::test::p::format(1797251400LL * 1000000 + 7999, false),
                     std::string{"15:30:00.007"});
    MOKA_CHECK_EQUAL(context, moka::clock::local_time::zone(1797251400), std::string{"MSK"});

    // Пояс с летним временем: 1 июля — CEST, UTC+2.
    context.set_case("local time summer");
    moka::clock::test::p::set_zone("CET-1CEST,M3.5.0,M10.5.0/3");
    MOKA_CHECK_EQUAL(context, moka::clock::test::p::format(1782900000LL * 1000000, true),
                     std::string{"2026-07-01 12:00:00.000"});
    MOKA_CHECK_EQUAL(context, moka::clock::local_time::zone(1782900000), std::string{"CEST"});
    MOKA_CHECK_EQUAL(context, moka::clock::local_time::zone(1797251400), std::string{"CET"});
    MOKA_CHECK_EQUAL(context, moka::clock::local_time::parse("2026-07-01 12:00").value_or(0),
                     1782900000LL);

    moka::clock::test::p::set_zone("UTC0");
}
