/**
 * @file moka_firmware_installer.h
 * @brief Объявление установки образа прошивки moka::firmware::installer.
 */

/**
 * @file moka_firmware_installer.cpp
 * @brief Установка образа прошивки: начало образа, стирание, запись кусками
 *        и проверка.
 */

#include "moka_firmware_installer.h"

#include "moka_firmware_update.h"

#include <esp_heap_caps.h>
#include <esp_ota_ops.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <memory>


/**
 * @class moka::firmware::installer
 * @brief Установка образа прошивки из любого источника: с SD-карты, из сети
 *        по слову оболочки или в фоне (раздел 7.9 документа об устройстве).
 *
 * run() читает образ кусками у источника (reader_fn) и пишет его в
 * свободный слот через moka::firmware::update:
 *
 * 1. Читает первый кусок — начало образа — и узнаёт по нему, что это за
 *    прошивка (moka::firmware::update::describe()). Обработчик начала
 *    решает, ставить ли её: так проверка обновлений отказывается от
 *    прошивки не новее работающей, ещё не тронув слот.
 * 2. Стирает место под образ: сразу, если размер известен, или по ходу
 *    записи.
 * 3. Пишет образ кусками по @c CHUNK_SIZE; после каждого куска зовёт
 *    обработчик хода, отдаёт процессор задаче простоя и проверяет отмену.
 * 4. Проверяет образ вместе с подписью и делает слот загрузочным.
 *
 * Чем кончилась установка, говорит install_result, а подробности — error(),
 * error_text() и written(). Сообщений класс не пишет и о Форте не знает:
 * слова оболочки (moka::shell::firmware_words) переводят итог в сообщения
 * и исключения, а фоновая проверка (moka::upgrade::service) — в события.
 * Незаконченная установка ничего не меняет: загрузочной остаётся
 * работающая прошивка.
 */


// Открытые

/**
 * @brief Создаёт установку без обработчиков.
 */
moka::firmware::installer::installer()
    : _head_handler{}
    , _stage_handler{}
    , _progress_handler{}
    , _cancel_check{}
    , _partition{nullptr}
    , _app{}
    , _written{0}
    , _error{ESP_OK}
    , _error_text{}
{
}

/**
 * @brief Ставит образ: пишет его в свободный слот, проверяет и делает
 *        загрузочным.
 *
 * Образ, который не образ прошивки ESP-IDF для этого чипа или больше
 * слота, отклоняется до записи. Между кусками процессор отдаётся задаче
 * простоя: запись во флеш-память ждёт, не отдавая ядро, и иначе сработал
 * бы сторожевой таймер задач.
 *
 * @param size Размер образа, байты; -1 — не известен.
 * @param read Читает образ кусками.
 * @return Чем кончилась установка; @c done — новая прошивка запустится
 *         при следующем перезапуске.
 */
moka::firmware::install_result moka::firmware::installer::run(long size, const reader_fn &read)
{
    _app = esp_app_desc_t{};
    _written = 0;
    _error = ESP_OK;
    _error_text.clear();

    moka::firmware::update update;
    _partition = update.partition();
    if (!_partition)
        return moka::firmware::install_result::no_slot;
    if (size >= 0 && static_cast<unsigned long>(size) > _partition->size)
        return moka::firmware::install_result::too_big;

    const std::unique_ptr<std::uint8_t, decltype(&heap_caps_free)> buffer{
        static_cast<std::uint8_t *>(
            heap_caps_malloc(CHUNK_SIZE, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA)),
        &heap_caps_free};
    if (!buffer)
        return moka::firmware::install_result::no_memory;
    const std::span<std::uint8_t> chunk{buffer.get(), CHUNK_SIZE};

    // Первый кусок — начало образа: по нему видно, что это за прошивка,
    // ещё до того, как слот стёрт.
    long length = fill(read, chunk);
    if (length < 0)
        return moka::firmware::install_result::read_failed;
    const esp_err_t check =
        moka::firmware::update::describe(chunk.first(static_cast<std::size_t>(length)), _app);
    if (check != ESP_OK)
        return check == ESP_ERR_NOT_SUPPORTED ? moka::firmware::install_result::other_chip
                                              : moka::firmware::install_result::not_image;
    if (_head_handler && !_head_handler(_app))
        return moka::firmware::install_result::declined;

    const bool is_size_known = size >= 0;
    if (is_size_known)
        stage(moka::firmware::install_stage::erasing);
    _error = update.begin(is_size_known ? static_cast<std::size_t>(size) : 0);
    if (_error != ESP_OK)
        return moka::firmware::install_result::erase_failed;

    stage(moka::firmware::install_stage::writing);
    while (length > 0)
    {
        _error = update.write(chunk.first(static_cast<std::size_t>(length)));
        if (_error != ESP_OK)
            return moka::firmware::install_result::write_failed;
        _written = update.written();
        if (_progress_handler)
            _progress_handler(_written, size);
        vTaskDelay(1);
        // Отменённое обновление отменяет деструктор update.
        if (_cancel_check && _cancel_check())
            return moka::firmware::install_result::cancelled;
        length = fill(read, chunk);
        if (length < 0)
            return moka::firmware::install_result::read_failed;
    }
    if (is_size_known && _written != static_cast<std::size_t>(size))
        return moka::firmware::install_result::short_image;

    stage(moka::firmware::install_stage::checking);
    _error = update.finish();
    if (_error == ESP_ERR_OTA_VALIDATE_FAILED)
        return moka::firmware::install_result::check_failed;
    if (_error != ESP_OK)
        return moka::firmware::install_result::finish_failed;
    return moka::firmware::install_result::done;
}


// Закрытые

/**
 * @brief Наполняет кусок образа: читает, пока кусок не полон или образ не
 *        кончился.
 *
 * Из сети данные приходят кусками любого размера, а describe() нужно
 * начало образа целиком: так каждый кусок, кроме последнего, полон.
 *
 * @param read Читает образ.
 * @param chunk Кусок.
 * @return Сколько байтов в куске; 0 — образ кончился; -1 — ошибка, её
 *         текст — в error_text().
 */
long moka::firmware::installer::fill(const reader_fn &read, std::span<std::uint8_t> chunk)
{
    std::size_t filled = 0;
    while (filled < chunk.size())
    {
        const long count = read(chunk.subspan(filled), _error_text);
        if (count < 0)
            return -1;
        if (count == 0)
            break;
        filled += static_cast<std::size_t>(count);
    }
    return static_cast<long>(filled);
}

/**
 * @brief Сообщает обработчику шаг установки, если обработчик задан.
 * @param stage Шаг.
 */
void moka::firmware::installer::stage(moka::firmware::install_stage stage) const
{
    if (_stage_handler)
        _stage_handler(stage);
}
