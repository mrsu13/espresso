#pragma once

#include "moka_firmware_install_result.h"
#include "moka_firmware_install_stage.h"
#include "moka_non_copyable.h"

#include <esp_app_desc.h>
#include <esp_err.h>
#include <esp_partition.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <utility>


namespace moka::firmware
{

class installer : moka::non_copyable
{

public:

    /**
     * @brief Читает следующие байты образа в @p data: сколько прочитано;
     *        0 — образ кончился; меньше нуля — ошибка, её текст — в @p error.
     */
    using reader_fn = std::function<long(std::span<std::uint8_t> data, std::string &error)>;

    /** @brief Обработчик начала образа: @c true — ставить образ, @c false — нет. */
    using head_fn = std::function<bool(const esp_app_desc_t &app)>;

    /** @brief Обработчик шага установки. */
    using stage_fn = std::function<void(moka::firmware::install_stage stage)>;

    /** @brief Обработчик хода записи: сколько записано и размер образа (-1 — не известен). */
    using progress_fn = std::function<void(std::size_t written, long size)>;

    /** @brief Проверка отмены: @c true — отменить установку. */
    using cancel_fn = std::function<bool()>;

    /**
     * @brief Кусок образа, который читается и пишется за раз, байты.
     *
     * Буфер — во внутренней ОЗУ, пригодной для DMA: в него карта читает
     * образ без копирования, и из него ESP-IDF пишет во флеш-память кусками
     * до 8 КБ, а из PSRAM писала бы по 32 байта.
     */
    static constexpr std::size_t CHUNK_SIZE = 4096;

    installer();

    inline void set_head_handler(head_fn handler);
    inline void set_stage_handler(stage_fn handler);
    inline void set_progress_handler(progress_fn handler);
    inline void set_cancel_check(cancel_fn check);

    moka::firmware::install_result run(long size, const reader_fn &read);

    inline const esp_partition_t *partition() const;
    inline const esp_app_desc_t &app() const;
    inline std::size_t written() const;
    inline esp_err_t error() const;
    inline const std::string &error_text() const;

private:

    long fill(const reader_fn &read, std::span<std::uint8_t> chunk);
    void stage(moka::firmware::install_stage stage) const;

    /** @brief Обработчик начала образа; пустой — ставить любой. */
    head_fn _head_handler;

    /** @brief Обработчик шага установки; может быть пустым. */
    stage_fn _stage_handler;

    /** @brief Обработчик хода записи; может быть пустым. */
    progress_fn _progress_handler;

    /** @brief Проверка отмены; пустая — установку не отменяют. */
    cancel_fn _cancel_check;

    /** @brief Слот, в который пишется образ; @c nullptr, если слотов нет. */
    const esp_partition_t *_partition;

    /** @brief Описание приложения из начала образа. */
    esp_app_desc_t _app;

    /** @brief Сколько байтов образа записано. */
    std::size_t _written;

    /** @brief Ошибка ESP-IDF шага, который не удался; @c ESP_OK — такой нет. */
    esp_err_t _error;

    /** @brief Текст ошибки чтения от источника образа. */
    std::string _error_text;
};

}


// Реализация

// Открытые

/**
 * @brief Задаёт обработчик начала образа — он решает, ставить ли образ.
 * @param handler Обработчик; пустой — ставить любой образ прошивки.
 */
void moka::firmware::installer::set_head_handler(head_fn handler)
{
    _head_handler = std::move(handler);
}

/**
 * @brief Задаёт обработчик шага установки — для сообщений.
 * @param handler Обработчик; может быть пустым.
 */
void moka::firmware::installer::set_stage_handler(stage_fn handler)
{
    _stage_handler = std::move(handler);
}

/**
 * @brief Задаёт обработчик хода записи — его зовут после каждого куска.
 * @param handler Обработчик; может быть пустым.
 */
void moka::firmware::installer::set_progress_handler(progress_fn handler)
{
    _progress_handler = std::move(handler);
}

/**
 * @brief Задаёт проверку отмены — её зовут между кусками.
 * @param check Проверка; пустая — установку не отменяют.
 */
void moka::firmware::installer::set_cancel_check(cancel_fn check)
{
    _cancel_check = std::move(check);
}

/**
 * @brief Возвращает слот, в который пишется образ.
 * @return Раздел флеш-памяти; @c nullptr до run() и если слотов нет.
 */
const esp_partition_t *moka::firmware::installer::partition() const
{
    return _partition;
}

/**
 * @brief Возвращает описание приложения из начала образа.
 * @return Описание; нулевое, пока начало не прочитано или если это не образ.
 */
const esp_app_desc_t &moka::firmware::installer::app() const
{
    return _app;
}

/**
 * @brief Возвращает, сколько байтов образа записано.
 * @return Байты.
 */
std::size_t moka::firmware::installer::written() const
{
    return _written;
}

/**
 * @brief Возвращает ошибку ESP-IDF шага, который не удался: стирания,
 *        записи, проверки.
 * @return Код; @c ESP_OK — такой ошибки не было.
 */
esp_err_t moka::firmware::installer::error() const
{
    return _error;
}

/**
 * @brief Возвращает текст ошибки чтения, который дал источник образа.
 * @return Текст; пустой, если чтение не сбоило.
 */
const std::string &moka::firmware::installer::error_text() const
{
    return _error_text;
}
