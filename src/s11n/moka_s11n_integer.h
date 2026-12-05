#pragma once


/**
 * @file
 * @brief Сериализация целых чисел: moka::s11n для типов moka::s11n_integer.
 */


#include "moka_s11n.h"
#include "moka_s11n_error.h"

#include "yyjson.h"

#include <array>
#include <bit>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <limits>
#include <string_view>
#include <utility>


namespace moka
{

/**
 * @brief Целый тип, который moka::s11n записывает числом JSON.
 *
 * Все знаковые и беззнаковые целые до 64 разрядов, кроме @c bool и типов
 * знаков (@c char, @c char8_t, @c char16_t, @c char32_t, @c wchar_t): у них
 * в JSON другое представление. Одна специализация на все целые нужна потому,
 * что на ESP32 @c int и @c std::int32_t (это @c long) — разные типы, а
 * значение из литерала, например @c set_value("mode", 2), имеет тип @c int.
 */
template<typename T>
concept s11n_integer =
    std::integral<T> && !std::same_as<T, bool> && !std::same_as<T, char>
    && !std::same_as<T, char8_t> && !std::same_as<T, char16_t> && !std::same_as<T, char32_t>
    && !std::same_as<T, wchar_t> && sizeof(T) <= sizeof(std::uint64_t);

/**
 * @brief Сериализация целого числа: число JSON.
 *
 * Значение пишется целым числом JSON. При разборе принимается только целое
 * число JSON, которое помещается в тип: дробное число — ошибка
 * @c moka::s11n_error::type_mismatch, слишком большое или отрицательное для
 * беззнакового типа — @c moka::s11n_error::out_of_range.
 *
 * @tparam T Целый тип.
 */
template<moka::s11n_integer T>
class s11n<T>
{

public:

    s11n() = delete;

    static inline std::string_view type();
    static inline yyjson_mut_val *json_type_spec(yyjson_mut_doc *doc);
    static inline yyjson_mut_val *to_json(yyjson_mut_doc *doc, T value);
    static inline std::expected<T, moka::s11n_error> from_json(const yyjson_val *json);
};

}


// Реализация

// Открытые

/**
 * @brief Возвращает имя типа для сообщений.
 * @return @c int8 … @c int64 для знаковых типов, @c uint8 … @c uint64 для
 *         беззнаковых — по разрядности; на ESP32 и @c int, и @c long —
 *         @c int32.
 */
template<moka::s11n_integer T>
std::string_view moka::s11n<T>::type()
{
    constexpr std::array<std::string_view, 4> SIGNED_NAMES{"int8", "int16", "int32", "int64"};
    constexpr std::array<std::string_view, 4> UNSIGNED_NAMES{"uint8", "uint16", "uint32",
                                                             "uint64"};
    // Номер имени — по размеру типа: 1, 2, 4 и 8 байтов дают 0, 1, 2 и 3.
    constexpr std::size_t INDEX = std::bit_width(sizeof(T)) - 1;

    if constexpr (std::numeric_limits<T>::is_signed)
        return SIGNED_NAMES[INDEX];
    else
        return UNSIGNED_NAMES[INDEX];
}

/**
 * @brief Строит схему значения по JSON Schema 2020-12.
 * @param doc Документ, в котором строится схема.
 * @return Объект @c {"type": "integer", "minimum": …, "maximum": …} с
 *         пределами типа; @c nullptr, если документу не хватило памяти.
 */
template<moka::s11n_integer T>
yyjson_mut_val *moka::s11n<T>::json_type_spec(yyjson_mut_doc *doc)
{
    yyjson_mut_val *spec = yyjson_mut_obj(doc);
    if (!spec)
        return nullptr;

    bool added = yyjson_mut_obj_add_str(doc, spec, "type", "integer");
    if constexpr (std::numeric_limits<T>::is_signed)
        added = added && yyjson_mut_obj_add_sint(doc, spec, "minimum", std::numeric_limits<T>::min())
                && yyjson_mut_obj_add_sint(doc, spec, "maximum", std::numeric_limits<T>::max());
    else
        added = added && yyjson_mut_obj_add_uint(doc, spec, "minimum", std::numeric_limits<T>::min())
                && yyjson_mut_obj_add_uint(doc, spec, "maximum", std::numeric_limits<T>::max());

    return added ? spec : nullptr;
}

/**
 * @brief Переводит число в JSON.
 * @param doc Документ, в котором создаётся значение.
 * @param value Число.
 * @return Целое число JSON; @c nullptr, если документу не хватило памяти.
 */
template<moka::s11n_integer T>
yyjson_mut_val *moka::s11n<T>::to_json(yyjson_mut_doc *doc, T value)
{
    if constexpr (std::numeric_limits<T>::is_signed)
        return yyjson_mut_sint(doc, value);
    else
        return yyjson_mut_uint(doc, value);
}

/**
 * @brief Получает число из JSON.
 * @param json Значение JSON; @c nullptr считается значением другого вида.
 * @return Число; @c moka::s11n_error::type_mismatch, если в JSON не целое
 *         число; @c moka::s11n_error::out_of_range, если оно не помещается в
 *         тип.
 */
template<moka::s11n_integer T>
std::expected<T, moka::s11n_error> moka::s11n<T>::from_json(const yyjson_val *json)
{
    // yyjson кладёт неотрицательные целые в uint, отрицательные — в sint;
    // std::in_range() сравнивает числа разной знаковости без ошибок
    // преобразования.
    if (yyjson_is_uint(json))
    {
        const std::uint64_t value = yyjson_get_uint(json);
        if (!std::in_range<T>(value))
            return std::unexpected{moka::s11n_error::out_of_range};
        return static_cast<T>(value);
    }
    if (yyjson_is_sint(json))
    {
        const std::int64_t value = yyjson_get_sint(json);
        if (!std::in_range<T>(value))
            return std::unexpected{moka::s11n_error::out_of_range};
        return static_cast<T>(value);
    }

    return std::unexpected{moka::s11n_error::type_mismatch};
}
