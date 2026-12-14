#pragma once


/**
 * @file
 * @brief Сериализация в JSON: шаблон moka::s11n и понятие moka::serializable.
 */


#include "yyjson.h"

#include <concepts>
#include <string_view>


namespace moka
{

/**
 * @brief Сериализация значений типа @p T в JSON и обратно.
 *
 * Шаблон только объявлен: тип становится сериализуемым, когда для него есть
 * специализация, и для несериализуемого типа программа не компилируется, а
 * не получает молча негодную замену. Специализация состоит из статических
 * функций:
 *
 * - @c type() — имя типа для сообщений: @c int32, @c float, @c bool,
 *   @c string;
 * - @c json_type_spec(doc) — схема значения по JSON Schema 2020-12;
 * - @c to_json(doc, value) — значение JSON в документе yyjson @p doc;
 * - @c from_json(json) — значение из JSON или ошибка @c moka::s11n_error.
 *
 * Функции, которые строят JSON, возвращают @c nullptr, если документу не
 * хватило памяти. Специализации собраны в moka_s11n_include.h.
 *
 * @tparam T Сериализуемый тип.
 */
template<typename T>
class s11n;

/**
 * @brief Тип, для которого есть специализация moka::s11n.
 *
 * Ограничивает шаблоны, которые сериализуют значения, — например,
 * moka::config::set_value(): для несериализуемого типа компилятор называет
 * невыполненное требование, а не ошибку внутри шаблона.
 */
template<typename T>
concept serializable = requires(yyjson_mut_doc *doc, const yyjson_val *json, const T &value) {
    { moka::s11n<T>::type() } -> std::convertible_to<std::string_view>;
    { moka::s11n<T>::json_type_spec(doc) } -> std::same_as<yyjson_mut_val *>;
    { moka::s11n<T>::to_json(doc, value) } -> std::same_as<yyjson_mut_val *>;
    moka::s11n<T>::from_json(json);
};

}
