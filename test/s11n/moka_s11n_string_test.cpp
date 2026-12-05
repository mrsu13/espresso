/**
 * @file moka_s11n_string_test.cpp
 * @brief Проверки сериализации строк moka::s11n<std::string>.
 */

#include "moka_s11n_tests.h"

#include <string>
#include <string_view>


// Строка сериализуется только как std::string: указатель или вид на чужую
// строку значением настройки быть не может.
static_assert(moka::serializable<std::string>);
static_assert(!moka::serializable<const char *>);
static_assert(!moka::serializable<std::string_view>);


/**
 * @brief Проверяет сериализацию строк.
 * @param context Счёт проверок.
 */
void moka::test::s11n_string_tests(moka::test::context &context)
{
    const std::string with_nul("x\0y", 3);

    context.set_case("string type name");
    MOKA_CHECK_EQUAL(context, std::string{moka::s11n<std::string>::type()}, std::string{"string"});

    // Знаки, которые JSON требует экранировать, экранируются; UTF-8 остаётся
    // как есть; нулевой байт строку не обрывает.
    context.set_case("string to JSON");
    MOKA_CHECK_EQUAL(context, moka::test::to_json_text(std::string{"ru"}), std::string{"\"ru\""});
    MOKA_CHECK_EQUAL(context, moka::test::to_json_text(std::string{}), std::string{"\"\""});
    MOKA_CHECK_EQUAL(context, moka::test::to_json_text(std::string{"a\"b\\c\n\x01"}),
                     std::string{R"("a\"b\\c\n\u0001")"});
    MOKA_CHECK_EQUAL(context, moka::test::to_json_text(std::string{"Привет"}),
                     std::string{"\"Привет\""});
    MOKA_CHECK_EQUAL(context, moka::test::to_json_text(with_nul), std::string{R"("x\u0000y")"});

    context.set_case("string from JSON");
    MOKA_CHECK(context, moka::test::from_json_text<std::string>("\"Привет\"") == "Привет");
    MOKA_CHECK(context, moka::test::from_json_text<std::string>(R"("a\"b\\c\n")") == "a\"b\\c\n");
    MOKA_CHECK(context, moka::test::from_json_text<std::string>(R"("x\u0000y")") == with_nul);
    MOKA_CHECK(context, moka::test::from_json_text<std::string>(R"("\u041f")") == "П");
    MOKA_CHECK(context, moka::test::from_json_text<std::string>(R"("\ud83d\ude00")")
                            == "\xF0\x9F\x98\x80");

    // Одинарные кавычки — расширение JSON5, оно выключено
    // (YYJSON_DISABLE_NON_STANDARD).
    context.set_case("string type mismatch");
    MOKA_CHECK(context,
               moka::test::from_json_text<std::string>("5") == moka::test::S11N_TYPE_MISMATCH);
    MOKA_CHECK(context,
               moka::test::from_json_text<std::string>("null") == moka::test::S11N_TYPE_MISMATCH);
    MOKA_CHECK(context, moka::test::from_json_text<std::string>(R"(["a"])")
                            == moka::test::S11N_TYPE_MISMATCH);
    MOKA_CHECK(context,
               moka::test::from_json_text<std::string>("'a'") == moka::test::S11N_TYPE_MISMATCH);
    MOKA_CHECK(context,
               moka::s11n<std::string>::from_json(nullptr) == moka::test::S11N_TYPE_MISMATCH);

    // Строку не в UTF-8 yyjson не пишет, и moka::config возвращает
    // ESP_ERR_INVALID_ARG.
    context.set_case("string not in JSON");
    MOKA_CHECK_EQUAL(context, moka::test::to_json_error(std::string{"\xFF\xFE"}),
                     YYJSON_WRITE_ERROR_INVALID_STRING);
    MOKA_CHECK_EQUAL(context, moka::test::to_json_error(std::string{"\xD0"}),
                     YYJSON_WRITE_ERROR_INVALID_STRING);
    MOKA_CHECK_EQUAL(context, moka::test::to_json_error(std::string{"ok"}), YYJSON_WRITE_SUCCESS);

    context.set_case("string schema");
    MOKA_CHECK_EQUAL(context, moka::test::json_type_spec_text<std::string>(),
                     std::string{R"({"type":"string"})"});
}
