/**
 * @file moka_firmware_update.h
 * @brief Объявление обновления прошивки moka::firmware::update.
 */

/**
 * @file moka_firmware_update.cpp
 * @brief Обновление прошивки: запись образа в свободный слот и его проверка.
 */

#include "moka_firmware_update.h"

#include <esp_image_format.h>
#include <sdkconfig.h>

#include <cstring>


/**
 * @class moka::firmware::update
 * @brief Обновление прошивки: образ пишется в слот флеш-памяти, из которого
 *        прошивка не работает (раздел 7.9 документа об устройстве).
 *
 * Откуда берутся байты образа — с SD-карты или из сети, — классу всё
 * равно: их отдают кусками по порядку.
 *
 * @code
 * moka::firmware::update update;
 * esp_err_t error = update.begin(size);
 * // ... update.write(chunk) для каждого куска ...
 * error = update.finish();
 * // ESP_OK: при следующем запуске загрузчик запустит новую прошивку.
 * @endcode
 *
 * finish() проверяет образ целиком: заголовки, контрольные суммы и
 * подпись. Подпись должна быть сделана тем же ключом, что и подпись
 * работающей прошивки: открытый ключ сборка встраивает в прошивку
 * (CONFIG_SECURE_SIGNED_ON_UPDATE_NO_SECURE_BOOT). Только проверенный
 * образ становится загрузочным. Незаконченное обновление — его прервали,
 * не хватило байтов, образ не прошёл проверку — ничего не меняет:
 * загрузочной остаётся работающая прошивка, а недописанный образ
 * загрузчик не запустит. Объект, разрушенный посреди обновления, отменяет
 * его.
 *
 * Что за образ, видно по его началу ещё до записи: describe() читает
 * описание приложения — имя проекта и версию.
 *
 * Пока флеш-память стирается и пишется, её кэш выключен: задачи другого
 * ядра ждут, а обработчики прерываний видеовывода работают и так.
 * Источник записи должен лежать во внутренней ОЗУ: из PSRAM ESP-IDF пишет
 * во флеш-память кусками по 32 байта, каждый раз выключая кэш.
 */


// Открытые

/**
 * @brief Создаёт обновление; запись начинает begin().
 *
 * Слот для записи — следующий за тем, из которого работает прошивка
 * (esp_ota_get_next_update_partition()).
 */
moka::firmware::update::update()
    : _partition{esp_ota_get_next_update_partition(nullptr)}
    , _handle{0}
    , _size{0}
    , _written{0}
{
}

/**
 * @brief Отменяет обновление, если оно не закончено.
 */
moka::firmware::update::~update()
{
    abort();
}

/**
 * @brief Читает описание приложения из начала образа.
 *
 * Проверяет, что байты — начало образа прошивки ESP-IDF для этого чипа, и
 * копирует описание приложения: имя проекта, версию, контрольную сумму
 * программы. Остальное проверяет finish(), когда образ записан целиком.
 *
 * @param head Первые байты образа — не меньше @c HEAD_SIZE.
 * @param app Описание приложения; заполняется, если образ подходит.
 * @return @c ESP_OK; @c ESP_ERR_INVALID_SIZE, если байтов меньше
 *         @c HEAD_SIZE; @c ESP_ERR_IMAGE_INVALID, если это не образ
 *         прошивки ESP-IDF; @c ESP_ERR_NOT_SUPPORTED, если образ — для
 *         другого чипа.
 */
esp_err_t moka::firmware::update::describe(std::span<const std::uint8_t> head,
                                           esp_app_desc_t &app)
{
    if (head.size() < HEAD_SIZE)
        return ESP_ERR_INVALID_SIZE;

    // Заголовки упакованы и в буфере могут лежать невыровненными, поэтому
    // они копируются, а не читаются по указателю.
    esp_image_header_t header;
    std::memcpy(&header, head.data(), sizeof(header));
    if (header.magic != ESP_IMAGE_HEADER_MAGIC)
        return ESP_ERR_IMAGE_INVALID;
    if (header.chip_id != CONFIG_IDF_FIRMWARE_CHIP_ID)
        return ESP_ERR_NOT_SUPPORTED;

    // Описание приложения — в начале первого сегмента, за его заголовком.
    esp_app_desc_t description;
    std::memcpy(&description,
                head.data() + sizeof(esp_image_header_t) + sizeof(esp_image_segment_header_t),
                sizeof(description));
    if (description.magic_word != ESP_APP_DESC_MAGIC_WORD)
        return ESP_ERR_IMAGE_INVALID;
    app = description;
    return ESP_OK;
}

/**
 * @brief Начинает обновление: стирает в свободном слоте место под образ.
 *
 * Если размер известен, стирается столько, сколько нужно образу, —
 * блоками по 64 КБ, это быстрее: на образ в 1 МБ уходит несколько секунд,
 * и всё это время вызов не возвращается. Если размер не известен,
 * флеш-память стирается по ходу записи, по сектору в 4 КБ. Незаконченное
 * прежнее обновление этого объекта отменяется.
 *
 * @param size Размер образа, байты; 0 — не известен.
 * @return @c ESP_OK; @c ESP_ERR_NOT_FOUND, если в таблице разделов нет
 *         слотов прошивки; @c ESP_ERR_INVALID_SIZE, если образ больше
 *         слота; ошибка esp_ota_begin().
 */
esp_err_t moka::firmware::update::begin(std::size_t size)
{
    abort();
    if (!_partition)
        return ESP_ERR_NOT_FOUND;
    if (size > _partition->size)
        return ESP_ERR_INVALID_SIZE;

    esp_ota_handle_t handle = 0;
    const esp_err_t error =
        esp_ota_begin(_partition, size ? size : OTA_WITH_SEQUENTIAL_WRITES, &handle);
    if (error != ESP_OK)
    {
        // esp_ota_begin() выдаёт описатель раньше, чем стирает слот, и,
        // если стереть не удалось, сама его не освобождает.
        if (handle)
            esp_ota_abort(handle);
        return error;
    }
    _handle = handle;
    _size = size;
    _written = 0;
    return ESP_OK;
}

/**
 * @brief Пишет следующий кусок образа.
 * @param data Байты образа — продолжение записанных; во внутренней ОЗУ.
 * @return @c ESP_OK; @c ESP_ERR_INVALID_STATE, если обновление не начато;
 *         @c ESP_ERR_INVALID_SIZE, если образ выходит длиннее, чем сказано
 *         begin(); @c ESP_ERR_OTA_VALIDATE_FAILED, если образ начинается не
 *         так, как образ прошивки; ошибка записи во флеш-память.
 */
esp_err_t moka::firmware::update::write(std::span<const std::uint8_t> data)
{
    if (!_handle)
        return ESP_ERR_INVALID_STATE;
    // Сверх размера, сказанного begin(), слот не стёрт.
    if (_size && data.size() > _size - _written)
        return ESP_ERR_INVALID_SIZE;

    const esp_err_t error = esp_ota_write(_handle, data.data(), data.size());
    if (error == ESP_OK)
        _written += data.size();
    return error;
}

/**
 * @brief Заканчивает обновление: проверяет образ и делает его загрузочным.
 *
 * Образ проверяется целиком: заголовки, контрольные суммы и подпись.
 * Проверенный образ загрузчик запустит при следующем запуске — «на пробу»:
 * подтвердить его должна сама новая прошивка
 * (moka::firmware::slot::confirm_running()). Обновление кончается при
 * любом исходе.
 *
 * @return @c ESP_OK; @c ESP_ERR_INVALID_STATE, если обновление не начато;
 *         @c ESP_ERR_INVALID_SIZE, если записано меньше, чем сказано
 *         begin(); @c ESP_ERR_OTA_VALIDATE_FAILED, если образ неполон,
 *         испорчен или подписан не тем ключом; ошибка записи во
 *         флеш-память.
 */
esp_err_t moka::firmware::update::finish()
{
    if (!_handle)
        return ESP_ERR_INVALID_STATE;
    if (_size && _written != _size)
    {
        abort();
        return ESP_ERR_INVALID_SIZE;
    }

    // esp_ota_end() освобождает описатель при любом исходе.
    const esp_ota_handle_t handle = _handle;
    _handle = 0;
    const esp_err_t error = esp_ota_end(handle);
    if (error != ESP_OK)
        return error;
    return esp_ota_set_boot_partition(_partition);
}

/**
 * @brief Отменяет незаконченное обновление.
 *
 * Загрузочной остаётся работающая прошивка; недописанный образ в
 * свободном слоте загрузчик не запустит.
 */
void moka::firmware::update::abort()
{
    if (!_handle)
        return;
    esp_ota_abort(_handle);
    _handle = 0;
}
