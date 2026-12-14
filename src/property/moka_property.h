#pragma once


/**
 * @file
 * @brief Свойство с типом значения: moka::property.
 */


#include "moka_base_property.h"
#include "moka_config.h"
#include "moka_property_info.h"
#include "moka_s11n_include.h"

#include <esp_err.h>

#include <cmath>
#include <concepts>
#include <cstdint>
#include <expected>
#include <functional>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <variant>


namespace moka
{

/**
 * @brief Свойство со значением типа @p T — настройка, которая помнится
 *        после перезапуска (moka::base_property).
 *
 * Свойство объявляется статическим объектом, а его справка — литералом во
 * флеш-памяти:
 * @code
 * moka::property<int> moka::shell::properties::video_mode{
 *     {.name = "video.mode",
 *      .manual = "( -- p )  " FF_TR_EN("Video mode\n...") FF_TR_RU("Видеорежим\n..."),
 *      .requires_restart = false},
 *     moka::vt::DEFAULT_MODE, &moka::shell::p::is_video_mode};
 * @endcode
 * value() читается без блокировок и из любой задачи; set_value() и reset()
 * вызывает только задача оболочки. Логическое свойство (@c bool) слова
 * оболочки видят флагом Форта: значение — −1 или 0, а задать его можно
 * любым числом, 0 — ложь.
 *
 * @tparam T Тип значения; у него должна быть сериализация moka::s11n.
 */
template<moka::serializable T>
class property : public moka::base_property
{

public:

    /** @brief Проверка значения: @c true, если значение допустимо. */
    using validator_fn = bool (*)(const T &value);

    /** @brief Обработчик изменения: применяет новое значение свойства. */
    using change_fn = std::function<void(const T &value)>;

    property(const moka::property_info &info, const T &default_value,
             validator_fn validator = nullptr);

    inline const T &value() const;
    inline const T &default_value() const;
    [[nodiscard]] esp_err_t set_value(const T &value);
    inline void set_change_handler(change_fn handler);

    std::string_view type() const override;
    moka::property_variant variant() const override;
    moka::property_variant default_variant() const override;
    [[nodiscard]] esp_err_t set_variant(const moka::property_variant &value) override;
    [[nodiscard]] esp_err_t reset() override;

private:

    [[nodiscard]] esp_err_t load(moka::config &config) override;
    bool is_valid(const T &value) const;
    static moka::property_variant to_variant(const T &value);

    /** @brief Значение свойства. */
    T _value;

    /** @brief Значение по умолчанию: с ним свойство создаётся, к нему возвращает reset(). */
    const T _default_value;

    /** @brief Проверка значения; @c nullptr — допустимо любое значение типа. */
    const validator_fn _validator;

    /** @brief Обработчик изменения; пуст, пока его не задали. */
    change_fn _change_handler;
};

}


// Реализация

// Открытые

/**
 * @brief Создаёт свойство и добавляет его в список всех свойств.
 *
 * Свойство — статический объект: оно создаётся до app_main(), а значение
 * из NVS получает в moka::base_property::load_all(); до тех пор у него
 * значение по умолчанию.
 *
 * @param info Имя, справка и когда действует новое значение.
 * @param default_value Значение по умолчанию.
 * @param validator Проверка значения; @c nullptr — допустимо любое значение
 *        типа.
 */
template<moka::serializable T>
moka::property<T>::property(const moka::property_info &info, const T &default_value,
                            validator_fn validator)
    : moka::base_property{info}
    , _value{default_value}
    , _default_value{default_value}
    , _validator{validator}
    , _change_handler{}
{
}

/**
 * @brief Возвращает значение свойства.
 * @return Значение.
 */
template<moka::serializable T>
const T &moka::property<T>::value() const
{
    return _value;
}

/**
 * @brief Возвращает значение свойства по умолчанию.
 * @return Значение по умолчанию.
 */
template<moka::serializable T>
const T &moka::property<T>::default_value() const
{
    return _default_value;
}

/**
 * @brief Задаёт значение свойства и сохраняет его в NVS.
 *
 * Недопустимое значение свойства не меняет: то, что не прошло проверку,
 * вещественное число, которого нет в JSON (NaN, бесконечность), строка не
 * в UTF-8. Допустимое значение свойство получает, даже если сохранить его
 * не удалось, — тогда оно действует до перезапуска. Затем значение
 * применяет обработчик изменения, если он задан.
 *
 * @param value Значение.
 * @return @c ESP_OK; @c ESP_ERR_INVALID_ARG, если значение недопустимо;
 *         иначе ошибка сохранения в NVS.
 */
template<moka::serializable T>
esp_err_t moka::property<T>::set_value(const T &value)
{
    if (!is_valid(value))
        return ESP_ERR_INVALID_ARG;

    // Значение, которого нет в JSON, хранилище не записывает: свойство
    // остаётся прежним.
    const esp_err_t err = storage().set_value(key().data(), value);
    if (err == ESP_ERR_INVALID_ARG)
        return err;

    _value = value;
    if (_change_handler)
        _change_handler(_value);

    return err;
}

/**
 * @brief Задаёт обработчик изменения — то, что применяет новое значение сразу.
 *
 * Обработчик вызывают set_value() и reset() в задаче, которая меняет
 * свойство, — в задаче оболочки. При запуске его не вызывают: значение,
 * прочитанное из NVS, программа берёт сама.
 *
 * @param handler Обработчик; пустой — свойство действует после
 *        перезапуска или там, где его значение читают.
 */
template<moka::serializable T>
void moka::property<T>::set_change_handler(change_fn handler)
{
    _change_handler = std::move(handler);
}

/**
 * @brief Возвращает имя типа значения.
 * @return Имя из moka::s11n: @c int32, @c float, @c bool, @c string.
 */
template<moka::serializable T>
std::string_view moka::property<T>::type() const
{
    return moka::s11n<T>::type();
}

/**
 * @brief Возвращает значение свойства для кода, который не знает его типа.
 * @return Целое, вещественное число или строка — по типу свойства;
 *         логическое значение — флаг Форта, −1 или 0.
 */
template<moka::serializable T>
moka::property_variant moka::property<T>::variant() const
{
    return to_variant(_value);
}

/**
 * @brief Возвращает значение по умолчанию для кода, который не знает типа свойства.
 * @return Целое, вещественное число или строка — по типу свойства;
 *         логическое значение — флаг Форта, −1 или 0.
 */
template<moka::serializable T>
moka::property_variant moka::property<T>::default_variant() const
{
    return to_variant(_default_value);
}

/**
 * @brief Задаёт значение свойства, полученное от кода, который не знает его
 *        типа, — от слов оболочки.
 *
 * Целое должно помещаться в тип свойства, а вещественное число — в
 * @c float: иначе это ошибка, а не усечение. Логическому свойству нужно
 * целое — флаг Форта: 0 — ложь, любое другое число — истина.
 *
 * @param value Значение того же вида, что variant().
 * @return Как у set_value(); @c ESP_ERR_INVALID_ARG и тогда, когда значение
 *         другого вида или не помещается в тип свойства.
 */
template<moka::serializable T>
esp_err_t moka::property<T>::set_variant(const moka::property_variant &value)
{
    if constexpr (std::same_as<T, std::string>)
    {
        const std::string *const text = std::get_if<std::string>(&value);
        return text ? set_value(*text) : ESP_ERR_INVALID_ARG;
    }
    else if constexpr (std::same_as<T, bool>)
    {
        const std::int64_t *const flag = std::get_if<std::int64_t>(&value);
        return flag ? set_value(*flag != 0) : ESP_ERR_INVALID_ARG;
    }
    else if constexpr (std::floating_point<T>)
    {
        const double *const number = std::get_if<double>(&value);
        if (!number || !(std::fabs(*number) <= std::numeric_limits<T>::max()))
            return ESP_ERR_INVALID_ARG;
        return set_value(static_cast<T>(*number));
    }
    else
    {
        const std::int64_t *const number = std::get_if<std::int64_t>(&value);
        if (!number || !std::in_range<T>(*number))
            return ESP_ERR_INVALID_ARG;
        return set_value(static_cast<T>(*number));
    }
}

/**
 * @brief Возвращает свойству значение по умолчанию и забывает сохранённое.
 *
 * Сохранённое значение стирается из NVS, а не заменяется значением по
 * умолчанию: если в новой версии программы оно другое, свойство получит
 * новое. Затем значение применяет обработчик изменения, если он задан.
 *
 * @return @c ESP_OK или ошибка NVS; значение по умолчанию свойство получает
 *         и при ошибке.
 */
template<moka::serializable T>
esp_err_t moka::property<T>::reset()
{
    _value = _default_value;
    const esp_err_t err = storage().remove(key().data());
    if (_change_handler)
        _change_handler(_value);

    return err;
}

// Закрытые

/**
 * @brief Читает значение свойства из хранилища.
 * @param config Хранилище свойств.
 * @return @c ESP_OK; @c ESP_ERR_NVS_NOT_FOUND, если значения там нет;
 *         @c ESP_ERR_INVALID_ARG, если сохранённое значение недопустимо;
 *         иначе ошибка чтения. Кроме как при @c ESP_OK, свойство получает
 *         значение по умолчанию.
 */
template<moka::serializable T>
esp_err_t moka::property<T>::load(moka::config &config)
{
    std::expected<T, esp_err_t> stored = config.value<T>(key().data());
    if (!stored || !is_valid(*stored))
    {
        _value = _default_value;
        return stored ? ESP_ERR_INVALID_ARG : stored.error();
    }

    _value = std::move(*stored);

    return ESP_OK;
}

/**
 * @brief Проверяет значение.
 * @param value Значение.
 * @return @c true, если значение допустимо: проходит проверку свойства, а
 *         вещественное число — ещё и не NaN и не бесконечность, которых
 *         нет в JSON.
 */
template<moka::serializable T>
bool moka::property<T>::is_valid(const T &value) const
{
    if constexpr (std::floating_point<T>)
    {
        if (!std::isfinite(value))
            return false;
    }
    return !_validator || _validator(value);
}

/**
 * @brief Переводит значение в вид для кода, который не знает типа свойства.
 *
 * Целое становится @c std::int64_t: беззнаковое 64-разрядное больше
 * @c INT64_MAX — отрицательным, но таких свойств нет. Логическое
 * значение — флаг Форта: истина — −1, ложь — 0.
 *
 * @param value Значение.
 * @return Целое, вещественное число или строка.
 */
template<moka::serializable T>
moka::property_variant moka::property<T>::to_variant(const T &value)
{
    if constexpr (std::same_as<T, std::string>)
        return value;
    else if constexpr (std::same_as<T, bool>)
        return std::int64_t{value ? -1 : 0};
    else if constexpr (std::floating_point<T>)
        return static_cast<double>(value);
    else
        return static_cast<std::int64_t>(value);
}
