/**
 * @file moka_s11n_float_test.cpp
 * @brief Проверки сериализации вещественных чисел moka::s11n<float>.
 */

#include "moka_s11n_tests.h"

#include <limits>
#include <string>


// Вещественные числа сериализуются только одинарной точности.
static_assert(moka::serializable<float>);
static_assert(!moka::serializable<double>);
static_assert(!moka::serializable<long double>);


/**
 * @brief Проверяет сериализацию вещественных чисел.
 * @param context Счёт проверок.
 */
void moka::test::s11n_float_tests(moka::test::context &context)
{
    context.set_case("float type name");
    MOKA_CHECK_EQUAL(context, std::string{moka::s11n<float>::type()}, std::string{"float"});

    // Собственный перевод чисел yyjson выключен (YYJSON_DISABLE_FAST_FP_CONV),
    // и число пишет snprintf() девятью значащими цифрами.
    context.set_case("float to JSON");
    MOKA_CHECK_EQUAL(context, moka::test::to_json_text(0.1f), std::string{"0.100000001"});
    MOKA_CHECK_EQUAL(context, moka::test::to_json_text(1.5f), std::string{"1.5"});
    MOKA_CHECK_EQUAL(context, moka::test::to_json_text(-2.0f), std::string{"-2.0"});
    MOKA_CHECK_EQUAL(context, moka::test::to_json_text(1e-7f), std::string{"1.00000001e-7"});

    // Девяти цифр хватает, чтобы любое число float читалось обратно точно.
    context.set_case("float round trip");
    for (const float value : {0.1f, 3.14159265f, 1e-7f, -2.5e30f, 0.0f,
                              std::numeric_limits<float>::max(),
                              std::numeric_limits<float>::lowest(),
                              std::numeric_limits<float>::min(),
                              std::numeric_limits<float>::denorm_min()})
        MOKA_CHECK(context,
                   moka::test::from_json_text<float>(moka::test::to_json_text(value)) == value);

    // Любое число JSON годится, целое тоже; число, которое не помещается во
    // float, становится бесконечностью.
    context.set_case("float from JSON");
    MOKA_CHECK(context, moka::test::from_json_text<float>("0.1") == 0.1f);
    MOKA_CHECK(context, moka::test::from_json_text<float>("3") == 3.0f);
    MOKA_CHECK(context, moka::test::from_json_text<float>("-7") == -7.0f);
    MOKA_CHECK(context, moka::test::from_json_text<float>("18446744073709551615")
                            == 18446744073709551615.0f);
    MOKA_CHECK(context, moka::test::from_json_text<float>("1e39")
                            == std::numeric_limits<float>::infinity());

    // NaN и Infinity — не JSON: расширения JSON5 выключены
    // (YYJSON_DISABLE_NON_STANDARD).
    context.set_case("float type mismatch");
    MOKA_CHECK(context,
               moka::test::from_json_text<float>("true") == moka::test::S11N_TYPE_MISMATCH);
    MOKA_CHECK(context,
               moka::test::from_json_text<float>("\"0.5\"") == moka::test::S11N_TYPE_MISMATCH);
    MOKA_CHECK(context,
               moka::test::from_json_text<float>("null") == moka::test::S11N_TYPE_MISMATCH);
    MOKA_CHECK(context,
               moka::test::from_json_text<float>("NaN") == moka::test::S11N_TYPE_MISMATCH);
    MOKA_CHECK(context,
               moka::test::from_json_text<float>("Infinity") == moka::test::S11N_TYPE_MISMATCH);
    MOKA_CHECK(context, moka::s11n<float>::from_json(nullptr) == moka::test::S11N_TYPE_MISMATCH);

    // NaN и бесконечностей в JSON нет: yyjson их не пишет, и moka::config
    // возвращает ESP_ERR_INVALID_ARG.
    context.set_case("float not in JSON");
    MOKA_CHECK_EQUAL(context, moka::test::to_json_error(std::numeric_limits<float>::quiet_NaN()),
                     YYJSON_WRITE_ERROR_NAN_OR_INF);
    MOKA_CHECK_EQUAL(context, moka::test::to_json_error(std::numeric_limits<float>::infinity()),
                     YYJSON_WRITE_ERROR_NAN_OR_INF);
    MOKA_CHECK_EQUAL(context, moka::test::to_json_error(-std::numeric_limits<float>::infinity()),
                     YYJSON_WRITE_ERROR_NAN_OR_INF);
    MOKA_CHECK_EQUAL(context, moka::test::to_json_error(0.5f), YYJSON_WRITE_SUCCESS);

    context.set_case("float schema");
    MOKA_CHECK_EQUAL(context, moka::test::json_type_spec_text<float>(),
                     std::string{R"({"type":"number"})"});
}
