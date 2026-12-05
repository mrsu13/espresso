#pragma once

#include "moka_non_copyable.h"
#include "moka_s11n_include.h"

#include "yyjson.h"

#include <esp_err.h>
#include <nvs.h>

#include <cstddef>
#include <expected>
#include <functional>
#include <optional>
#include <string_view>
#include <utility>


namespace moka
{

class config : moka::non_copyable
{

public:

    using visitor_fn =
        std::function<bool(std::size_t index, std::string_view name, nvs_type_t type)>;

    config();
    ~config();

    [[nodiscard]] esp_err_t open(std::string_view name_space);
    void close();
    inline bool is_open() const;

    [[nodiscard]] esp_err_t reset();
    [[nodiscard]] esp_err_t remove(std::string_view name);
    [[nodiscard]] esp_err_t for_each(const moka::config::visitor_fn &visitor) const;

    template<moka::serializable T>
    [[nodiscard]] std::expected<T, esp_err_t> value(std::string_view name) const;
    template<moka::serializable T>
    [[nodiscard]] esp_err_t set_value(std::string_view name, const T &value);

private:

    using json_writer_fn = std::function<yyjson_mut_val *(yyjson_mut_doc *doc)>;
    using json_reader_fn =
        std::function<std::expected<void, moka::s11n_error>(const yyjson_val *json)>;

    [[nodiscard]] esp_err_t write_json(std::string_view name, std::string_view type,
                                       const moka::config::json_writer_fn &write);
    [[nodiscard]] esp_err_t read_json(std::string_view name, std::string_view type,
                                      const moka::config::json_reader_fn &read) const;

    /**
     * @brief Описатель открытого пространства имён NVS.
     *
     * Пуст, пока open() не открыл хранилище и после close(): так закрытое
     * хранилище не путается с описателем, у которого случайно то же число.
     */
    std::optional<nvs_handle_t> _nvs;
};

}


// Реализация

// Открытые

/**
 * @brief Проверяет, открыто ли хранилище.
 * @return @c true, если open() открыл пространство имён и close() его ещё
 *         не закрыл.
 */
bool moka::config::is_open() const
{
    return _nvs.has_value();
}

/**
 * @brief Читает значение настройки.
 *
 * Значение хранится текстом JSON (см. set_value()) и разбирается
 * специализацией @c moka::s11n<T>. Отсутствие настройки — не сбой, а
 * обычный случай для ещё не записанной: о нём в журнал не пишется, и
 * вызывающий берёт значение по умолчанию.
 *
 * @code
 * const int mode = config.value<int>("video_mode").value_or(2);
 * @endcode
 *
 * @tparam T Тип значения; у него должна быть специализация @c moka::s11n.
 * @param name Имя настройки, не длиннее 15 знаков.
 * @return Значение; @c ESP_ERR_NVS_NOT_FOUND, если такой настройки нет;
 *         @c ESP_ERR_NVS_TYPE_MISMATCH, если записанное значение — не
 *         значение типа @p T; иначе код ошибки ESP-IDF.
 */
template<moka::serializable T>
std::expected<T, esp_err_t> moka::config::value(std::string_view name) const
{
    std::optional<T> result{};
    const esp_err_t err =
        read_json(name, moka::s11n<T>::type(),
                  [&](const yyjson_val *json) -> std::expected<void, moka::s11n_error>
                  {
                      std::expected<T, moka::s11n_error> parsed = moka::s11n<T>::from_json(json);
                      if (!parsed)
                          return std::unexpected{parsed.error()};
                      result.emplace(std::move(*parsed));
                      return {};
                  });
    if (err != ESP_OK)
        return std::unexpected{err};

    return std::move(*result);
}

/**
 * @brief Записывает значение настройки.
 *
 * Значение переводит в JSON специализация @c moka::s11n<T>, и в NVS оно
 * хранится строкой с этим текстом: @c 42, @c 0.5, @c "ru". Значение сразу
 * сохраняется в памяти: настройка переживает и перезапуск, и выключение
 * платы, даже если хранилище не закрыто.
 *
 * @tparam T Тип значения; у него должна быть специализация @c moka::s11n.
 *         Строка передаётся как @c std::string.
 * @param name Имя настройки, не длиннее 15 знаков.
 * @param value Значение.
 * @return @c ESP_OK; @c ESP_ERR_INVALID_ARG, если значения нет в JSON:
 *         NaN, бесконечность, строка не в UTF-8; иначе код ошибки ESP-IDF.
 */
template<moka::serializable T>
esp_err_t moka::config::set_value(std::string_view name, const T &value)
{
    return write_json(name, moka::s11n<T>::type(),
                      [&](yyjson_mut_doc *doc) { return moka::s11n<T>::to_json(doc, value); });
}
