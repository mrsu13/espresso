/**
 * @file moka_s11n_integer_test.cpp
 * @brief Проверки сериализации целых чисел moka::s11n<T> для типов moka::s11n_integer.
 */

#include "moka_s11n_tests.h"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>


// Целые от 8 до 64 разрядов со знаком и без сериализуются числом.
// Символьные типы — нет: у них нет однозначной записи в JSON, и шаблоны
// moka::config для них не компилируются. bool — не целое: у него своя
// сериализация, true и false JSON (moka_s11n_bool_test.cpp).
static_assert(moka::serializable<int>);
static_assert(moka::serializable<long>);
static_assert(moka::serializable<long long>);
static_assert(moka::serializable<std::int8_t>);
static_assert(moka::serializable<std::uint8_t>);
static_assert(moka::serializable<std::int16_t>);
static_assert(moka::serializable<std::uint16_t>);
static_assert(moka::serializable<std::int32_t>);
static_assert(moka::serializable<std::uint32_t>);
static_assert(moka::serializable<std::int64_t>);
static_assert(moka::serializable<std::uint64_t>);
static_assert(moka::serializable<std::size_t>);
static_assert(!moka::s11n_integer<bool>);
static_assert(!moka::serializable<char>);
static_assert(!moka::serializable<char8_t>);
static_assert(!moka::serializable<char16_t>);
static_assert(!moka::serializable<char32_t>);
static_assert(!moka::serializable<wchar_t>);


/**
 * @brief Проверяет сериализацию целых чисел.
 * @param context Счёт проверок.
 */
void moka::test::s11n_integer_tests(moka::test::context &context)
{
    context.set_case("integer type names");
    MOKA_CHECK_EQUAL(context, std::string{moka::s11n<std::int8_t>::type()}, std::string{"int8"});
    MOKA_CHECK_EQUAL(context, std::string{moka::s11n<std::int16_t>::type()}, std::string{"int16"});
    MOKA_CHECK_EQUAL(context, std::string{moka::s11n<int>::type()}, std::string{"int32"});
    MOKA_CHECK_EQUAL(context, std::string{moka::s11n<std::int64_t>::type()}, std::string{"int64"});
    MOKA_CHECK_EQUAL(context, std::string{moka::s11n<std::uint8_t>::type()}, std::string{"uint8"});
    MOKA_CHECK_EQUAL(context, std::string{moka::s11n<std::uint16_t>::type()},
                     std::string{"uint16"});
    MOKA_CHECK_EQUAL(context, std::string{moka::s11n<std::uint32_t>::type()},
                     std::string{"uint32"});
    MOKA_CHECK_EQUAL(context, std::string{moka::s11n<std::uint64_t>::type()},
                     std::string{"uint64"});

    // std::int8_t и std::uint8_t — signed char и unsigned char, но пишутся
    // числами, а не знаками.
    context.set_case("integer to JSON");
    MOKA_CHECK_EQUAL(context, moka::test::to_json_text(-5), std::string{"-5"});
    MOKA_CHECK_EQUAL(context, moka::test::to_json_text<std::int8_t>(-128), std::string{"-128"});
    MOKA_CHECK_EQUAL(context, moka::test::to_json_text<std::uint8_t>(255), std::string{"255"});
    MOKA_CHECK_EQUAL(context, moka::test::to_json_text<std::int16_t>(-32768),
                     std::string{"-32768"});
    MOKA_CHECK_EQUAL(context, moka::test::to_json_text<std::uint16_t>(65535),
                     std::string{"65535"});
    MOKA_CHECK_EQUAL(context, moka::test::to_json_text(2147483647L), std::string{"2147483647"});
    MOKA_CHECK_EQUAL(context, moka::test::to_json_text<std::uint32_t>(4294967295U),
                     std::string{"4294967295"});
    MOKA_CHECK_EQUAL(context, moka::test::to_json_text(std::numeric_limits<std::int64_t>::min()),
                     std::string{"-9223372036854775808"});
    MOKA_CHECK_EQUAL(context, moka::test::to_json_text(std::numeric_limits<std::uint64_t>::max()),
                     std::string{"18446744073709551615"});

    context.set_case("integer from JSON");
    MOKA_CHECK(context, moka::test::from_json_text<int>("-5") == -5);
    MOKA_CHECK(context, moka::test::from_json_text<int>("2147483647") == 2147483647);
    MOKA_CHECK(context, moka::test::from_json_text<std::int8_t>("-128") == -128);
    MOKA_CHECK(context, moka::test::from_json_text<std::uint8_t>("255") == 255);
    MOKA_CHECK(context, moka::test::from_json_text<std::int16_t>("-32768") == -32768);
    MOKA_CHECK(context, moka::test::from_json_text<std::uint16_t>("65535") == 65535);
    MOKA_CHECK(context, moka::test::from_json_text<std::uint32_t>("4294967295") == 4294967295U);
    MOKA_CHECK(context, moka::test::from_json_text<std::int64_t>("-9223372036854775808")
                            == std::numeric_limits<std::int64_t>::min());
    MOKA_CHECK(context, moka::test::from_json_text<std::uint64_t>("18446744073709551615")
                            == std::numeric_limits<std::uint64_t>::max());

    // Число, которое не помещается в тип, — ошибка, а не усечение: 300 не
    // становится 44 в std::uint8_t.
    context.set_case("integer out of range");
    MOKA_CHECK(context, moka::test::from_json_text<int>("2147483648")
                            == moka::test::S11N_OUT_OF_RANGE);
    MOKA_CHECK(context, moka::test::from_json_text<std::int8_t>("128")
                            == moka::test::S11N_OUT_OF_RANGE);
    MOKA_CHECK(context, moka::test::from_json_text<std::int8_t>("-129")
                            == moka::test::S11N_OUT_OF_RANGE);
    MOKA_CHECK(context, moka::test::from_json_text<std::uint8_t>("300")
                            == moka::test::S11N_OUT_OF_RANGE);
    MOKA_CHECK(context, moka::test::from_json_text<std::uint8_t>("-1")
                            == moka::test::S11N_OUT_OF_RANGE);
    MOKA_CHECK(context, moka::test::from_json_text<std::int16_t>("32768")
                            == moka::test::S11N_OUT_OF_RANGE);
    MOKA_CHECK(context, moka::test::from_json_text<std::uint16_t>("65536")
                            == moka::test::S11N_OUT_OF_RANGE);
    MOKA_CHECK(context, moka::test::from_json_text<std::uint16_t>("-1")
                            == moka::test::S11N_OUT_OF_RANGE);
    MOKA_CHECK(context, moka::test::from_json_text<std::uint32_t>("4294967296")
                            == moka::test::S11N_OUT_OF_RANGE);
    MOKA_CHECK(context, moka::test::from_json_text<std::int64_t>("9223372036854775808")
                            == moka::test::S11N_OUT_OF_RANGE);
    MOKA_CHECK(context, moka::test::from_json_text<std::uint64_t>("-1")
                            == moka::test::S11N_OUT_OF_RANGE);

    // Число больше 64 разрядов yyjson читает как вещественное. 0x10 — не
    // JSON: расширения JSON5 выключены (YYJSON_DISABLE_NON_STANDARD).
    context.set_case("integer type mismatch");
    MOKA_CHECK(context, moka::test::from_json_text<int>("1.5") == moka::test::S11N_TYPE_MISMATCH);
    MOKA_CHECK(context, moka::test::from_json_text<int>("1e3") == moka::test::S11N_TYPE_MISMATCH);
    MOKA_CHECK(context,
               moka::test::from_json_text<int>("\"5\"") == moka::test::S11N_TYPE_MISMATCH);
    MOKA_CHECK(context, moka::test::from_json_text<int>("true") == moka::test::S11N_TYPE_MISMATCH);
    MOKA_CHECK(context, moka::test::from_json_text<int>("null") == moka::test::S11N_TYPE_MISMATCH);
    MOKA_CHECK(context, moka::test::from_json_text<int>("[1]") == moka::test::S11N_TYPE_MISMATCH);
    MOKA_CHECK(context, moka::test::from_json_text<int>("0x10") == moka::test::S11N_TYPE_MISMATCH);
    MOKA_CHECK(context, moka::test::from_json_text<std::uint64_t>("18446744073709551616")
                            == moka::test::S11N_TYPE_MISMATCH);
    MOKA_CHECK(context, moka::s11n<int>::from_json(nullptr) == moka::test::S11N_TYPE_MISMATCH);

    context.set_case("integer schema");
    MOKA_CHECK_EQUAL(context, moka::test::json_type_spec_text<std::int8_t>(),
                     std::string{R"({"type":"integer","minimum":-128,"maximum":127})"});
    MOKA_CHECK_EQUAL(context, moka::test::json_type_spec_text<std::uint16_t>(),
                     std::string{R"({"type":"integer","minimum":0,"maximum":65535})"});
    MOKA_CHECK_EQUAL(
        context, moka::test::json_type_spec_text<std::int64_t>(),
        std::string{
            R"({"type":"integer","minimum":-9223372036854775808,"maximum":9223372036854775807})"});
    MOKA_CHECK_EQUAL(
        context, moka::test::json_type_spec_text<std::uint64_t>(),
        std::string{R"({"type":"integer","minimum":0,"maximum":18446744073709551615})"});
}
