/**
 * @file moka_s11n_bool.h
 * @brief Объявление сериализации логических значений moka::s11n<bool>.
 */

/**
 * @file moka_s11n_bool.cpp
 * @brief Сериализация логических значений в JSON.
 */

#include "moka_s11n_bool.h"


/**
 * @class moka::s11n< bool >
 * @brief Сериализация логического значения: @c true или @c false JSON.
 *
 * Числом логическое значение не пишется и из числа не читается: у JSON для
 * него свой вид. Флаг Форта — @c true или @c false, −1 или 0, — переводят
 * в @c bool и обратно не сериализация и не свойство, а слова оболочки
 * (ff_push_bool(), ff_pop_bool()).
 */


// Открытые

/**
 * @brief Возвращает имя типа для сообщений.
 * @return @c bool.
 */
std::string_view moka::s11n<bool>::type()
{
    return "bool";
}

/**
 * @brief Строит схему значения по JSON Schema 2020-12.
 * @param doc Документ, в котором строится схема.
 * @return Объект @c {"type": "boolean"}; @c nullptr, если документу не
 *         хватило памяти.
 */
yyjson_mut_val *moka::s11n<bool>::json_type_spec(yyjson_mut_doc *doc)
{
    yyjson_mut_val *spec = yyjson_mut_obj(doc);
    if (!spec || !yyjson_mut_obj_add_str(doc, spec, "type", "boolean"))
        return nullptr;
    return spec;
}

/**
 * @brief Переводит логическое значение в JSON.
 * @param doc Документ, в котором создаётся значение.
 * @param value Значение.
 * @return @c true или @c false JSON; @c nullptr, если документу не хватило
 *         памяти.
 */
yyjson_mut_val *moka::s11n<bool>::to_json(yyjson_mut_doc *doc, bool value)
{
    return yyjson_mut_bool(doc, value);
}

/**
 * @brief Получает логическое значение из JSON.
 * @param json Значение JSON; @c nullptr считается значением другого вида.
 * @return Значение; @c moka::s11n_error::type_mismatch, если в JSON не
 *         @c true и не @c false — в том числе число.
 */
std::expected<bool, moka::s11n_error> moka::s11n<bool>::from_json(const yyjson_val *json)
{
    if (!yyjson_is_bool(json))
        return std::unexpected{moka::s11n_error::type_mismatch};
    return yyjson_get_bool(json);
}
