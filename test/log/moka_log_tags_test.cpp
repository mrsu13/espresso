/**
 * @file moka_log_tags_test.cpp
 * @brief Проверки списка меток журнала moka::log::tags.
 */

#include "moka_log_tests.h"

#include "moka_log_tags.h"


/**
 * @brief Проверяет список меток.
 * @param context Счёт проверок.
 */
void moka::log::test::tags_tests(moka::test::context &context)
{
    context.set_case("tags empty");
    const moka::log::tags all{""};
    MOKA_CHECK(context, all.empty());
    MOKA_CHECK(context, all.contains("vt"));
    MOKA_CHECK(context, all.contains("ulp"));
    MOKA_CHECK(context, moka::log::tags{"   "}.empty());

    context.set_case("tags list");
    const moka::log::tags some{"  vt   shell "};
    MOKA_CHECK(context, !some.empty());
    MOKA_CHECK(context, some.contains("vt"));
    MOKA_CHECK(context, some.contains("shell"));
    MOKA_CHECK(context, !some.contains("ulp"));
    MOKA_CHECK(context, !some.contains("v"));
    MOKA_CHECK(context, !some.contains("vts"));
    MOKA_CHECK(context, !some.contains(""));
}
