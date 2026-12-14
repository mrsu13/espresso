#pragma once


/**
 * @file
 * @brief Наборы проверок сериализации moka::s11n и общие для них помощники.
 */


#include "moka_test.h"

#include "moka_s11n_include.h"

#include "yyjson.h"

#include <cstdlib>
#include <expected>
#include <string>
#include <string_view>


namespace moka::test
{

void s11n_integer_tests(moka::test::context &context);
void s11n_float_tests(moka::test::context &context);
void s11n_bool_tests(moka::test::context &context);
void s11n_string_tests(moka::test::context &context);

/** @brief Ошибка «число вне диапазона типа» — для сравнения с результатом разбора. */
inline constexpr std::unexpected<moka::s11n_error> S11N_OUT_OF_RANGE{
    moka::s11n_error::out_of_range};

/** @brief Ошибка «в JSON значение другого вида» — для сравнения с результатом разбора. */
inline constexpr std::unexpected<moka::s11n_error> S11N_TYPE_MISMATCH{
    moka::s11n_error::type_mismatch};

template<moka::serializable T>
std::string to_json_text(const T &value);
template<moka::serializable T>
yyjson_write_code to_json_error(const T &value);
template<moka::serializable T>
std::expected<T, moka::s11n_error> from_json_text(std::string_view text);
template<moka::serializable T>
std::string json_type_spec_text();

}


// Реализация

// Открытые

/**
 * @brief Переводит значение в текст JSON, как это делает moka::config.
 * @tparam T Сериализуемый тип.
 * @param value Значение.
 * @return Текст JSON; пустая строка, если yyjson не смог его записать.
 */
template<moka::serializable T>
std::string moka::test::to_json_text(const T &value)
{
    yyjson_mut_doc *doc = yyjson_mut_doc_new(nullptr);
    yyjson_mut_doc_set_root(doc, moka::s11n<T>::to_json(doc, value));
    char *text = yyjson_mut_write(doc, YYJSON_WRITE_NOFLAG, nullptr);
    std::string result{text ? text : ""};
    std::free(text);
    yyjson_mut_doc_free(doc);
    return result;
}

/**
 * @brief Узнаёт, с каким кодом yyjson пишет значение в текст JSON.
 * @tparam T Сериализуемый тип.
 * @param value Значение.
 * @return @c YYJSON_WRITE_SUCCESS или код ошибки записи yyjson.
 */
template<moka::serializable T>
yyjson_write_code moka::test::to_json_error(const T &value)
{
    yyjson_mut_doc *doc = yyjson_mut_doc_new(nullptr);
    yyjson_mut_doc_set_root(doc, moka::s11n<T>::to_json(doc, value));
    yyjson_write_err err{};
    char *text = yyjson_mut_write_opts(doc, YYJSON_WRITE_NOFLAG, nullptr, nullptr, &err);
    std::free(text);
    yyjson_mut_doc_free(doc);
    return err.code;
}

/**
 * @brief Разбирает текст JSON и получает из него значение, как это делает
 *        moka::config.
 *
 * Текст, который не JSON, даёт @c moka::s11n_error::type_mismatch:
 * from_json() тогда получает @c nullptr.
 *
 * @tparam T Сериализуемый тип.
 * @param text Текст JSON.
 * @return Значение или ошибка разбора.
 */
template<moka::serializable T>
std::expected<T, moka::s11n_error> moka::test::from_json_text(std::string_view text)
{
    yyjson_doc *doc = yyjson_read(text.data(), text.size(), YYJSON_READ_NOFLAG);
    std::expected<T, moka::s11n_error> result =
        moka::s11n<T>::from_json(yyjson_doc_get_root(doc));
    yyjson_doc_free(doc);
    return result;
}

/**
 * @brief Возвращает схему значения текстом JSON.
 * @tparam T Сериализуемый тип.
 * @return Схема JSON Schema; пустая строка, если её не удалось записать.
 */
template<moka::serializable T>
std::string moka::test::json_type_spec_text()
{
    yyjson_mut_doc *doc = yyjson_mut_doc_new(nullptr);
    yyjson_mut_doc_set_root(doc, moka::s11n<T>::json_type_spec(doc));
    char *text = yyjson_mut_write(doc, YYJSON_WRITE_NOFLAG, nullptr);
    std::string result{text ? text : ""};
    std::free(text);
    yyjson_mut_doc_free(doc);
    return result;
}
