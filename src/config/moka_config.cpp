/**
 * @file moka_config.h
 * @brief Объявление хранилища настроек moka::config.
 */

/**
 * @file moka_config.cpp
 * @brief Хранилище настроек в энергонезависимой памяти (NVS) ESP32.
 */

#include "moka_config.h"

#include "moka_log.h"

#include <nvs_flash.h>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <memory>
#include <string>


namespace
{

/** @brief Метка журнала файла: её берут макросы MOKA_LOGE … MOKA_LOGV (moka_log.h). */
constexpr const char *MOKA_LOG_TAG = "config";

}


namespace moka::p
{

/**
 * @brief Имя ключа или пространства имён NVS со знаком конца строки.
 *
 * NVS принимает имена как строки C длиной не больше
 * @c NVS_KEY_NAME_MAX_SIZE − 1 знаков; такое имя помещается в массив целиком
 * вместе с завершающим нулём, без памяти из кучи.
 */
using nvs_name = std::array<char, NVS_KEY_NAME_MAX_SIZE>;

/**
 * @brief Удалитель для @c std::unique_ptr, который освобождает документ,
 *        прочитанный yyjson_read().
 *
 * @c yyjson_doc_free() объявлена встраиваемой с @c always_inline, и её адрес
 * в @c std::unique_ptr не годится: при -Og GCC превращает вызов по такому
 * указателю в прямой, не может его встроить и останавливает сборку.
 * Удалитель-класс вызывает функцию напрямую.
 */
struct yyjson_doc_deleter
{
    void operator()(yyjson_doc *doc) const;
};

[[nodiscard]] std::expected<moka::p::nvs_name, esp_err_t> to_nvs_name(std::string_view name);

}


/**
 * @class moka::config
 * @brief Настройки программы в энергонезависимой памяти (NVS) ESP32.
 *
 * Хранилище — одно пространство имён NVS в разделе @c nvs таблицы разделов:
 * пары «имя — значение», которые переживают перезапуск и выключение платы.
 * У каждой части программы своё пространство имён, и имена её настроек не
 * пересекаются с чужими. Имена пространств имён и настроек — не длиннее
 * 15 знаков: так ограничивает NVS.
 *
 * Значение настройки — любого типа, для которого есть специализация
 * @c moka::s11n: целое, @c float, @c std::string. В NVS оно хранится
 * строкой с текстом JSON (set_value(), value()), поэтому тип значения
 * можно узнать по тексту, а новые типы добавляются без изменения
 * хранилища.
 *
 * Хранилище создаётся закрытым и открывается open(); деструктор закрывает
 * его. Записанное значение сразу сохраняется в памяти.
 *
 * Функции, которые обращаются к NVS, возвращают код ошибки ESP-IDF и пишут
 * о сбое в журнал; закрытое хранилище даёт @c ESP_ERR_NVS_INVALID_HANDLE.
 */

/**
 * @typedef moka::config::visitor_fn
 * @brief Функция, которой for_each() передаёт настройки одну за другой.
 *
 * Получает номер настройки по порядку перебора (с 0), её имя и тип значения
 * в NVS — у значений, записанных set_value(), это @c NVS_TYPE_STR. Имя
 * действительно только во время вызова. Вернув @c false, функция
 * останавливает перебор; @c true — продолжает.
 */

/**
 * @typedef moka::config::json_writer_fn
 * @brief Функция, которая строит значение настройки в документе JSON.
 *
 * Получает документ yyjson и возвращает созданное в нём значение или
 * @c nullptr, если документу не хватило памяти. Её даёт write_json()
 * шаблон set_value().
 */

/**
 * @typedef moka::config::json_reader_fn
 * @brief Функция, которая разбирает значение настройки из JSON.
 *
 * Получает разобранное значение JSON и сообщает, получилось ли извлечь из
 * него значение нужного типа. Её даёт read_json() шаблон value().
 */


// Открытые

/**
 * @brief Создаёт закрытое хранилище; открывает его open().
 */
moka::config::config()
    : _nvs{}
{
}

/**
 * @brief Закрывает хранилище, если оно открыто.
 */
moka::config::~config()
{
    close();
}

/**
 * @brief Открывает пространство имён NVS для чтения и записи.
 *
 * Открытое раньше пространство имён сначала закрывается. Раздел NVS
 * готовится один раз на всю программу: повторный вызов @c nvs_flash_init()
 * ничего не делает. Если в разделе нет свободных страниц или его разметила
 * другая версия NVS, раздел стирается со всеми настройками всех частей
 * программы и размечается заново — так советует документация ESP-IDF.
 *
 * @param name_space Имя пространства имён, не длиннее 15 знаков.
 * @return @c ESP_OK; @c ESP_ERR_NVS_KEY_TOO_LONG, если имя длиннее, чем
 *         допускает NVS; иначе ошибка подготовки раздела или открытия.
 */
esp_err_t moka::config::open(std::string_view name_space)
{
    close();

    const std::expected<moka::p::nvs_name, esp_err_t> name = moka::p::to_nvs_name(name_space);
    if (!name)
        return name.error();

    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND)
    {
        MOKA_LOGI("NVS partition was truncated and needs to be erased.");
        err = nvs_flash_erase();
        if (err != ESP_OK)
        {
            MOKA_LOGE("Failed to erase the NVS partition: %s.", esp_err_to_name(err));
            return err;
        }
        err = nvs_flash_init();
    }
    if (err != ESP_OK)
    {
        MOKA_LOGE("Failed to initialize the NVS partition: %s.", esp_err_to_name(err));
        return err;
    }

    nvs_handle_t nvs = 0;
    err = nvs_open(name->data(), NVS_READWRITE, &nvs);
    if (err != ESP_OK)
    {
        MOKA_LOGE("Failed to open NVS namespace '%s': %s.", name->data(), esp_err_to_name(err));
        return err;
    }

    _nvs = nvs;

    MOKA_LOGD("NVS namespace '%s' opened.", name->data());

    return ESP_OK;
}

/**
 * @brief Сохраняет изменения и закрывает хранилище.
 *
 * Закрытое хранилище можно закрыть ещё раз: вызов ничего не делает. Ошибка
 * сохранения попадает в журнал, а хранилище всё равно закрывается.
 */
void moka::config::close()
{
    if (!_nvs)
        return;

    const esp_err_t err = nvs_commit(*_nvs);
    if (err != ESP_OK)
        MOKA_LOGE("Failed to commit NVS changes: %s.", esp_err_to_name(err));

    nvs_close(*_nvs);
    _nvs.reset();
}

/**
 * @brief Стирает все настройки хранилища.
 *
 * Стираются только настройки этого пространства имён; настройки других
 * частей программы остаются. Хранилище после этого открыто и пусто.
 *
 * @return @c ESP_OK или код ошибки ESP-IDF.
 */
esp_err_t moka::config::reset()
{
    if (!_nvs)
        return ESP_ERR_NVS_INVALID_HANDLE;

    esp_err_t err = nvs_erase_all(*_nvs);
    if (err == ESP_OK)
        err = nvs_commit(*_nvs);
    if (err != ESP_OK)
        MOKA_LOGE("Failed to reset the configuration: %s.", esp_err_to_name(err));

    return err;
}

/**
 * @brief Стирает одну настройку.
 *
 * Настройки, которой нет, стирать не нужно: это не ошибка. Изменение сразу
 * сохраняется в памяти.
 *
 * @param name Имя настройки, не длиннее 15 знаков.
 * @return @c ESP_OK или код ошибки ESP-IDF.
 */
esp_err_t moka::config::remove(std::string_view name)
{
    if (!_nvs)
        return ESP_ERR_NVS_INVALID_HANDLE;

    const std::expected<moka::p::nvs_name, esp_err_t> key = moka::p::to_nvs_name(name);
    if (!key)
        return key.error();

    esp_err_t err = nvs_erase_key(*_nvs, key->data());
    if (err == ESP_ERR_NVS_NOT_FOUND)
        return ESP_OK;
    if (err == ESP_OK)
        err = nvs_commit(*_nvs);
    if (err != ESP_OK)
        MOKA_LOGE("Failed to remove configuration value '%s': %s.", key->data(),
                  esp_err_to_name(err));

    return err;
}

/**
 * @brief Перебирает настройки хранилища.
 *
 * Настройки идут в том порядке, в каком их хранит NVS.
 *
 * @param visitor Функция, которая получает каждую настройку
 *        (см. @c moka::config::visitor_fn) и может остановить перебор.
 * @return @c ESP_OK, если перебраны все настройки или перебор остановил
 *         @p visitor; иначе код ошибки ESP-IDF.
 */
esp_err_t moka::config::for_each(const moka::config::visitor_fn &visitor) const
{
    if (!_nvs)
        return ESP_ERR_NVS_INVALID_HANDLE;

    nvs_iterator_t it = nullptr;
    esp_err_t err = nvs_entry_find_in_handle(*_nvs, NVS_TYPE_ANY, &it);
    for (std::size_t index = 0; err == ESP_OK; ++index)
    {
        nvs_entry_info_t info{};
        // Итератор и info не пустые, поэтому nvs_entry_info() не ошибается.
        nvs_entry_info(it, &info);
        if (!visitor(index, info.key, info.type))
            break;
        err = nvs_entry_next(&it);
    }
    // Итератор освобождается и тогда, когда перебор останавливает visitor;
    // в конце перебора NVS оставляет в it nullptr, и освобождать нечего.
    nvs_release_iterator(it);

    if (err == ESP_ERR_NVS_NOT_FOUND) // Настройки кончились.
        return ESP_OK;
    if (err != ESP_OK)
        MOKA_LOGE("Failed to list the configuration: %s.", esp_err_to_name(err));

    return err;
}

// Закрытые

/**
 * @brief Записывает значение настройки текстом JSON.
 *
 * Строит документ функцией @p write, пишет его текстом и сохраняет в NVS
 * строкой. На этом основан шаблон set_value(): всё, что не зависит от типа
 * значения, — здесь, в одном месте и с журналом.
 *
 * @param name Имя настройки, не длиннее 15 знаков.
 * @param type Имя типа значения для сообщений.
 * @param write Функция, которая строит значение в документе.
 * @return @c ESP_OK; @c ESP_ERR_NO_MEM, если не хватило памяти на документ
 *         или текст; @c ESP_ERR_INVALID_ARG, если значения нет в JSON (NaN,
 *         бесконечность, строка не в UTF-8); иначе код ошибки ESP-IDF.
 */
esp_err_t moka::config::write_json(std::string_view name, std::string_view type,
                                   const moka::config::json_writer_fn &write)
{
    if (!_nvs)
        return ESP_ERR_NVS_INVALID_HANDLE;

    const std::expected<moka::p::nvs_name, esp_err_t> key = moka::p::to_nvs_name(name);
    if (!key)
        return key.error();

    const std::unique_ptr<yyjson_mut_doc, decltype(&yyjson_mut_doc_free)> doc{
        yyjson_mut_doc_new(nullptr), &yyjson_mut_doc_free};
    yyjson_mut_val *root = doc ? write(doc.get()) : nullptr;
    if (!root)
    {
        MOKA_LOGE("Out of memory serializing configuration value '%s' (%.*s).", key->data(),
                  static_cast<int>(type.size()), type.data());
        return ESP_ERR_NO_MEM;
    }
    yyjson_mut_doc_set_root(doc.get(), root);

    // Текст пишет yyjson в память от malloc(), освобождать её — free().
    yyjson_write_err write_err{};
    const std::unique_ptr<char, decltype(&std::free)> text{
        yyjson_mut_write_opts(doc.get(), YYJSON_WRITE_NOFLAG, nullptr, nullptr, &write_err),
        &std::free};
    if (!text)
    {
        if (write_err.code == YYJSON_WRITE_ERROR_MEMORY_ALLOCATION)
        {
            MOKA_LOGE("Out of memory writing configuration value '%s' as JSON.", key->data());
            return ESP_ERR_NO_MEM;
        }
        // Значения, которых нет в JSON: NaN, бесконечность, строка не в UTF-8.
        MOKA_LOGE("Configuration value '%s' cannot be written as JSON: %s.", key->data(),
                  write_err.msg);
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t err = nvs_set_str(*_nvs, key->data(), text.get());
    if (err != ESP_OK)
    {
        MOKA_LOGE("Failed to set configuration value '%s': %s.", key->data(),
                  esp_err_to_name(err));
        return err;
    }

    err = nvs_commit(*_nvs);
    if (err != ESP_OK)
        MOKA_LOGE("Failed to commit configuration value '%s': %s.", key->data(),
                  esp_err_to_name(err));

    return err;
}

/**
 * @brief Читает значение настройки, записанное текстом JSON.
 *
 * Достаёт из NVS строку, разбирает её как JSON и отдаёт значение функции
 * @p read. На этом основан шаблон value(): всё, что не зависит от типа
 * значения, — здесь, в одном месте и с журналом. Отсутствие настройки в
 * журнал не пишется.
 *
 * @param name Имя настройки, не длиннее 15 знаков.
 * @param type Имя ожидаемого типа значения для сообщений.
 * @param read Функция, которая извлекает значение нужного типа.
 * @return @c ESP_OK; @c ESP_ERR_NVS_NOT_FOUND, если такой настройки нет;
 *         @c ESP_ERR_NVS_TYPE_MISMATCH, если записано не значение типа
 *         @p type; иначе код ошибки ESP-IDF.
 */
esp_err_t moka::config::read_json(std::string_view name, std::string_view type,
                                  const moka::config::json_reader_fn &read) const
{
    if (!_nvs)
        return ESP_ERR_NVS_INVALID_HANDLE;

    const std::expected<moka::p::nvs_name, esp_err_t> key = moka::p::to_nvs_name(name);
    if (!key)
        return key.error();

    // Первый вызов узнаёт длину строки вместе с завершающим нулём, второй
    // читает её.
    std::size_t size = 0;
    esp_err_t err = nvs_get_str(*_nvs, key->data(), nullptr, &size);
    std::string text;
    if (err == ESP_OK)
    {
        text.resize(size);
        err = nvs_get_str(*_nvs, key->data(), text.data(), &size);
    }
    if (err != ESP_OK)
    {
        if (err != ESP_ERR_NVS_NOT_FOUND)
            MOKA_LOGE("Failed to get configuration value '%s': %s.", key->data(),
                      esp_err_to_name(err));
        return err;
    }

    const std::unique_ptr<yyjson_doc, moka::p::yyjson_doc_deleter> doc{
        yyjson_read(text.data(), size - 1, YYJSON_READ_NOFLAG)};
    if (!doc)
    {
        MOKA_LOGE("Configuration value '%s' is not valid JSON.", key->data());
        return ESP_ERR_NVS_TYPE_MISMATCH;
    }

    const std::expected<void, moka::s11n_error> result = read(yyjson_doc_get_root(doc.get()));
    if (!result)
    {
        if (result.error() == moka::s11n_error::out_of_range)
            MOKA_LOGE("Configuration value '%s' is out of range for %.*s.", key->data(),
                      static_cast<int>(type.size()), type.data());
        else
            MOKA_LOGE("Configuration value '%s' is not a %.*s.", key->data(),
                      static_cast<int>(type.size()), type.data());
        return ESP_ERR_NVS_TYPE_MISMATCH;
    }

    return ESP_OK;
}

/**
 * @brief Переводит имя в имя NVS — строку C в массиве фиксированной длины.
 *
 * Программа передаёт имена как @c std::string_view, а NVS принимает строки
 * C с завершающим нулём.
 *
 * @param name Имя ключа или пространства имён.
 * @return Имя с завершающим нулём; @c ESP_ERR_NVS_KEY_TOO_LONG, если оно
 *         длиннее, чем допускает NVS.
 */
std::expected<moka::p::nvs_name, esp_err_t> moka::p::to_nvs_name(std::string_view name)
{
    moka::p::nvs_name result{};
    if (name.size() >= result.size())
    {
        MOKA_LOGE("NVS name '%.*s' is longer than %zu characters.", static_cast<int>(name.size()),
                  name.data(), result.size() - 1);
        return std::unexpected{ESP_ERR_NVS_KEY_TOO_LONG};
    }

    std::copy(name.begin(), name.end(), result.begin());

    return result;
}

/**
 * @brief Освобождает документ.
 * @param doc Документ; @c nullptr допустим.
 */
void moka::p::yyjson_doc_deleter::operator()(yyjson_doc *doc) const
{
    yyjson_doc_free(doc);
}
