/**
 * @file moka_s11n_string.h
 * @brief Объявление сериализации строк moka::s11n<std::string>.
 */

/**
 * @file moka_s11n_string.cpp
 * @brief Сериализация строк в JSON.
 */

#include "moka_s11n_string.h"


/**
 * @class moka::s11n< std::string >
 * @brief Сериализация строки: строка JSON.
 *
 * Строка копируется в документ целиком, вместе с нулевыми байтами, если они
 * в ней есть; знаки, которые JSON требует экранировать, экранирует запись
 * yyjson. Строка — в UTF-8, как и весь текст Moka.
 */


// Открытые

/**
 * @brief Возвращает имя типа для сообщений.
 * @return @c string.
 */
std::string_view moka::s11n<std::string>::type()
{
    return "string";
}

/**
 * @brief Строит схему значения по JSON Schema 2020-12.
 * @param doc Документ, в котором строится схема.
 * @return Объект @c {"type": "string"}; @c nullptr, если документу не
 *         хватило памяти.
 */
yyjson_mut_val *moka::s11n<std::string>::json_type_spec(yyjson_mut_doc *doc)
{
    yyjson_mut_val *spec = yyjson_mut_obj(doc);
    if (!spec || !yyjson_mut_obj_add_str(doc, spec, "type", "string"))
        return nullptr;
    return spec;
}

/**
 * @brief Переводит строку в JSON.
 * @param doc Документ, в котором создаётся значение; строка копируется в
 *        его память.
 * @param value Строка.
 * @return Строка JSON; @c nullptr, если документу не хватило памяти.
 */
yyjson_mut_val *moka::s11n<std::string>::to_json(yyjson_mut_doc *doc, const std::string &value)
{
    return yyjson_mut_strncpy(doc, value.data(), value.size());
}

/**
 * @brief Получает строку из JSON.
 * @param json Значение JSON; @c nullptr считается значением другого вида.
 * @return Строка; @c moka::s11n_error::type_mismatch, если в JSON не строка.
 */
std::expected<std::string, moka::s11n_error>
moka::s11n<std::string>::from_json(const yyjson_val *json)
{
    if (!yyjson_is_str(json))
        return std::unexpected{moka::s11n_error::type_mismatch};
    return std::string{yyjson_get_str(json), yyjson_get_len(json)};
}
