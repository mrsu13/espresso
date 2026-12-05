/**
 * @file moka_s11n_float.h
 * @brief Объявление сериализации вещественных чисел moka::s11n<float>.
 */

/**
 * @file moka_s11n_float.cpp
 * @brief Сериализация вещественных чисел одинарной точности в JSON.
 */

#include "moka_s11n_float.h"


/**
 * @class moka::s11n< float >
 * @brief Сериализация числа @c float: число JSON.
 *
 * Значение пишется девятью значащими цифрами — столько нужно, чтобы любое
 * число @c float читалось обратно точно: 0.1 пишется как 0.100000001.
 * Самую короткую запись (0.1) дал бы собственный перевод чисел yyjson, но
 * в Moka он выключен: он занимал больше килобайта стека
 * (@c YYJSON_DISABLE_FAST_FP_CONV в @c src/CMakeLists.txt), и число
 * пишет @c snprintf() библиотеки C. NaN и бесконечностей в JSON нет:
 * значение с ними yyjson не запишет.
 *
 * При разборе принимается любое число JSON, целое или дробное; число,
 * которое не помещается в @c float, становится бесконечностью.
 */


// Открытые

/**
 * @brief Возвращает имя типа для сообщений.
 * @return @c float.
 */
std::string_view moka::s11n<float>::type()
{
    return "float";
}

/**
 * @brief Строит схему значения по JSON Schema 2020-12.
 * @param doc Документ, в котором строится схема.
 * @return Объект @c {"type": "number"}; @c nullptr, если документу не
 *         хватило памяти.
 */
yyjson_mut_val *moka::s11n<float>::json_type_spec(yyjson_mut_doc *doc)
{
    yyjson_mut_val *spec = yyjson_mut_obj(doc);
    if (!spec || !yyjson_mut_obj_add_str(doc, spec, "type", "number"))
        return nullptr;
    return spec;
}

/**
 * @brief Переводит число в JSON.
 * @param doc Документ, в котором создаётся значение.
 * @param value Число.
 * @return Число JSON; @c nullptr, если документу не хватило памяти.
 */
yyjson_mut_val *moka::s11n<float>::to_json(yyjson_mut_doc *doc, float value)
{
    return yyjson_mut_float(doc, value);
}

/**
 * @brief Получает число из JSON.
 * @param json Значение JSON; @c nullptr считается значением другого вида.
 * @return Число; @c moka::s11n_error::type_mismatch, если в JSON не число.
 */
std::expected<float, moka::s11n_error> moka::s11n<float>::from_json(const yyjson_val *json)
{
    if (!yyjson_is_num(json))
        return std::unexpected{moka::s11n_error::type_mismatch};
    return static_cast<float>(yyjson_get_num(json));
}
