/**
 * @file moka_firmware_version_test.cpp
 * @brief Проверки номера версии прошивки moka::firmware::version.
 */

#include "moka_firmware_tests.h"

#include "moka_firmware_version.h"

#include <optional>


namespace
{

/**
 * @brief Сравнивает разобранный номер с ожидаемым.
 * @param parsed Номер или пусто.
 * @param major Первое число.
 * @param minor Второе число.
 * @param patch Третье число.
 * @return @c true, если номер разобран и равен ожидаемому.
 */
bool is_version(const std::optional<moka::firmware::version> &parsed, int major, int minor,
                int patch)
{
    return parsed
        && *parsed == moka::firmware::version{.major = major, .minor = minor, .patch = patch};
}

}


/**
 * @brief Проверяет номер версии прошивки.
 * @param context Счёт проверок.
 */
void moka::firmware::test::version_tests(moka::test::context &context)
{
    context.set_case("version parse");
    MOKA_CHECK(context, is_version(moka::firmware::version::parse("0.1.2"), 0, 1, 2));
    MOKA_CHECK(context, is_version(moka::firmware::version::parse("0.1.2-a3ab0db"), 0, 1, 2));
    MOKA_CHECK(context,
               is_version(moka::firmware::version::parse("1.20.300-a3ab0db-dirty"), 1, 20, 300));
    MOKA_CHECK(context, is_version(moka::firmware::version::parse("2.0.0+build7"), 2, 0, 0));
    MOKA_CHECK(context, is_version(moka::firmware::version::parse("010.0.1"), 10, 0, 1));

    // Не номер: не три числа, знак, лишнее за номером, пусто.
    context.set_case("version not a number");
    MOKA_CHECK(context, !moka::firmware::version::parse(""));
    MOKA_CHECK(context, !moka::firmware::version::parse("a3ab0db"));
    MOKA_CHECK(context, !moka::firmware::version::parse("0.1"));
    MOKA_CHECK(context, !moka::firmware::version::parse("0.1."));
    MOKA_CHECK(context, !moka::firmware::version::parse("0..1"));
    MOKA_CHECK(context, !moka::firmware::version::parse("-1.0.0"));
    MOKA_CHECK(context, !moka::firmware::version::parse("0.-1.0"));
    MOKA_CHECK(context, !moka::firmware::version::parse("0.1.2.3"));
    MOKA_CHECK(context, !moka::firmware::version::parse("0.1.2a"));
    MOKA_CHECK(context, !moka::firmware::version::parse(" 0.1.2"));
    MOKA_CHECK(context, !moka::firmware::version::parse("99999999999.0.0"));

    // Числа сравниваются по значению, от первого.
    context.set_case("version order");
    const moka::firmware::version v0_9_9{.major = 0, .minor = 9, .patch = 9};
    const moka::firmware::version v0_10_0{.major = 0, .minor = 10, .patch = 0};
    const moka::firmware::version v1_0_0{.major = 1, .minor = 0, .patch = 0};
    MOKA_CHECK(context, v0_9_9 < v0_10_0);
    MOKA_CHECK(context, v0_10_0 < v1_0_0);
    MOKA_CHECK(context, *moka::firmware::version::parse("0.1.2-a3ab0db")
                            == *moka::firmware::version::parse("0.1.2-5d2f8a1-dirty"));
}
