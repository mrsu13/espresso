/**
 * @file moka_s11n_bool_test.cpp
 * @brief Проверки сериализации логических значений moka::s11n<bool>.
 */

#include "moka_s11n_tests.h"

#include <string>


static_assert(moka::serializable<bool>);


/**
 * @brief Проверяет сериализацию логических значений.
 * @param context Счёт проверок.
 */
void moka::test::s11n_bool_tests(moka::test::context &context)
{
    context.set_case("bool type name");
    MOKA_CHECK_EQUAL(context, std::string{moka::s11n<bool>::type()}, std::string{"bool"});

    context.set_case("bool to JSON");
    MOKA_CHECK_EQUAL(context, moka::test::to_json_text(true), std::string{"true"});
    MOKA_CHECK_EQUAL(context, moka::test::to_json_text(false), std::string{"false"});

    context.set_case("bool from JSON");
    MOKA_CHECK(context, moka::test::from_json_text<bool>("true") == true);
    MOKA_CHECK(context, moka::test::from_json_text<bool>("false") == false);

    // Число, строка и null — не логическое значение, даже 0 и 1.
    context.set_case("bool type mismatch");
    MOKA_CHECK(context, moka::test::from_json_text<bool>("1") == moka::test::S11N_TYPE_MISMATCH);
    MOKA_CHECK(context, moka::test::from_json_text<bool>("0") == moka::test::S11N_TYPE_MISMATCH);
    MOKA_CHECK(context,
               moka::test::from_json_text<bool>("\"true\"") == moka::test::S11N_TYPE_MISMATCH);
    MOKA_CHECK(context, moka::test::from_json_text<bool>("null") == moka::test::S11N_TYPE_MISMATCH);
    MOKA_CHECK(context, moka::s11n<bool>::from_json(nullptr) == moka::test::S11N_TYPE_MISMATCH);

    context.set_case("bool schema");
    MOKA_CHECK_EQUAL(context, moka::test::json_type_spec_text<bool>(),
                     std::string{R"({"type":"boolean"})"});
}
