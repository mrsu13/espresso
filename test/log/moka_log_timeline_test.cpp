/**
 * @file moka_log_timeline_test.cpp
 * @brief Проверки шкалы времени журнала moka::log::timeline.
 */

#include "moka_log_tests.h"

#include "moka_log_timeline.h"

#include <cstdint>
#include <optional>


/**
 * @brief Проверяет шкалу времени.
 * @param context Счёт проверок.
 */
void moka::log::test::timeline_tests(moka::test::context &context)
{
    // Время не известно: шкала продолжает последнюю запись по времени от
    // запуска.
    context.set_case("timeline continues");
    moka::log::timeline scale;
    scale.start(1000000, std::nullopt, 500);
    MOKA_CHECK(context, !scale.is_dated());
    MOKA_CHECK_EQUAL(context, static_cast<long long>(scale.now(500)), 1000001);
    MOKA_CHECK_EQUAL(context, static_cast<long long>(scale.now(600)), 1000101);
    MOKA_CHECK_EQUAL(context, static_cast<long long>(scale.now(600)), 1000102);
    MOKA_CHECK_EQUAL(context, static_cast<long long>(scale.now(550)), 1000103);

    // Часы поставили впервые: запись о часах со временем журнала до этого,
    // и шкала догоняет настоящее время.
    context.set_case("timeline first clock");
    const std::optional<moka::log::clock_event> first = scale.set_wall(5000000000ULL, 1600);
    MOKA_CHECK(context, first.has_value());
    if (first)
    {
        MOKA_CHECK_EQUAL(context, static_cast<long long>(first->log_time), 1001101);
        MOKA_CHECK_EQUAL(context, static_cast<long long>(first->wall_time), 5000000000LL);
    }
    MOKA_CHECK(context, scale.is_dated());
    MOKA_CHECK_EQUAL(context, static_cast<long long>(scale.now(2600)), 5000001000LL);

    // Сдвиг меньше секунды записи не стоит; вперёд шкала идёт сразу.
    context.set_case("timeline small step");
    MOKA_CHECK(context, !scale.set_wall(5000001500ULL, 2600));
    MOKA_CHECK_EQUAL(context, static_cast<long long>(scale.now(2600)), 5000001500LL);
    MOKA_CHECK(context, !scale.set_wall(5000001200ULL, 2600));
    MOKA_CHECK_EQUAL(context, static_cast<long long>(scale.now(2600)), 5000001501LL);

    // Часы ушли назад: запись о часах, а шкала назад не идёт.
    context.set_case("timeline step back");
    const std::optional<moka::log::clock_event> back = scale.set_wall(4000000000ULL, 3600);
    MOKA_CHECK(context, back.has_value());
    if (back)
    {
        MOKA_CHECK_EQUAL(context, static_cast<long long>(back->log_time), 5000002500LL);
        MOKA_CHECK_EQUAL(context, static_cast<long long>(back->wall_time), 4000000000LL);
    }
    MOKA_CHECK_EQUAL(context, static_cast<long long>(scale.now(4600)), 5000003500LL);

    // Часы пережили перезапуск: время журнала — сразу настоящее, но не
    // раньше последней записи.
    context.set_case("timeline known at start");
    moka::log::timeline known;
    known.start(100, 7000000000ULL, 20);
    MOKA_CHECK(context, known.is_dated());
    MOKA_CHECK_EQUAL(context, static_cast<long long>(known.now(30)), 7000000010LL);
    MOKA_CHECK(context, !known.set_wall(7000000500ULL, 30));
    moka::log::timeline behind;
    behind.start(9000000000ULL, 7000000000ULL, 0);
    MOKA_CHECK_EQUAL(context, static_cast<long long>(behind.now(0)), 9000000001LL);
}
