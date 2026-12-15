#pragma once

#include "moka_config.h"
#include "moka_non_copyable.h"
#include "moka_property_info.h"
#include "moka_property_key.h"

#include <esp_err.h>

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <variant>


namespace moka
{

using property_variant = std::variant<bool, std::int64_t, double, std::string>;

class base_property : moka::non_copyable
{

public:

    virtual ~base_property();

    static moka::base_property *first();
    static moka::base_property *find(std::string_view name);
    [[nodiscard]] static esp_err_t load_all();
    [[nodiscard]] static esp_err_t reset_all();

    inline moka::base_property *next() const;
    inline const char *name() const;
    inline std::array<char, moka::PROPERTY_KEY_SIZE> key() const;
    inline const char *manual() const;
    inline bool requires_restart() const;

    virtual std::string_view type() const = 0;
    virtual moka::property_variant variant() const = 0;
    virtual moka::property_variant default_variant() const = 0;
    [[nodiscard]] virtual esp_err_t set_variant(const moka::property_variant &value) = 0;
    [[nodiscard]] virtual esp_err_t reset() = 0;

protected:

    explicit base_property(const moka::property_info &info);

    static moka::config &storage();

private:

    [[nodiscard]] virtual esp_err_t load(moka::config &config) = 0;

    /** @brief Первое свойство в списке всех свойств; @c nullptr, пока свойств нет. */
    static moka::base_property *_first;

    /** @brief Имя, справка и когда действует новое значение. */
    const moka::property_info _info;

    /** @brief Следующее по имени свойство; @c nullptr у последнего. */
    moka::base_property *_next;
};

}


// Реализация

// Открытые

/**
 * @brief Возвращает следующее по имени свойство.
 * @return Свойство; @c nullptr, если это свойство — последнее.
 */
moka::base_property *moka::base_property::next() const
{
    return _next;
}

/**
 * @brief Возвращает имя свойства.
 * @return Имя его слова.
 */
const char *moka::base_property::name() const
{
    return _info.name;
}

/**
 * @brief Возвращает ключ, под которым значение свойства лежит в NVS.
 * @return Имя, если оно не длиннее 15 знаков, иначе его начало и хеш
 *         (moka::property_key()).
 */
std::array<char, moka::PROPERTY_KEY_SIZE> moka::base_property::key() const
{
    return moka::property_key(_info.name);
}

/**
 * @brief Возвращает справку свойства на всех языках.
 * @return Литерал, как справка слова ff: стековая нотация, затем переводы
 *         с названием первой строкой; язык выбирает ff_tr_copy().
 */
const char *moka::base_property::manual() const
{
    return _info.manual;
}

/**
 * @brief Сообщает, действует ли новое значение только после перезапуска.
 * @return @c true — после перезапуска; @c false — сразу.
 */
bool moka::base_property::requires_restart() const
{
    return _info.requires_restart;
}
