#pragma once

#include "moka_non_copyable.h"

#include <esp_app_desc.h>
#include <esp_app_format.h>
#include <esp_err.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>

#include <cstddef>
#include <cstdint>
#include <span>


namespace moka::firmware
{

class update : moka::non_copyable
{

public:

    /**
     * @brief Сколько первых байтов образа читает describe(): заголовок образа,
     *        заголовок первого сегмента и описание приложения.
     */
    static constexpr std::size_t HEAD_SIZE =
        sizeof(esp_image_header_t) + sizeof(esp_image_segment_header_t) + sizeof(esp_app_desc_t);

    update();
    ~update();

    static esp_err_t describe(std::span<const std::uint8_t> head, esp_app_desc_t &app);

    esp_err_t begin(std::size_t size);
    esp_err_t write(std::span<const std::uint8_t> data);
    esp_err_t finish();
    void abort();

    inline const esp_partition_t *partition() const;
    inline std::size_t size() const;
    inline std::size_t written() const;

private:

    /**
     * @brief Слот, в который пишется образ, — не тот, из которого работает
     *        прошивка; @c nullptr, если в таблице разделов нет слотов.
     */
    const esp_partition_t *_partition;

    /** @brief Описатель обновления ESP-IDF; 0 — обновление не идёт. */
    esp_ota_handle_t _handle;

    /** @brief Размер образа, байты; 0 — размер не известен. */
    std::size_t _size;

    /** @brief Сколько байтов образа записано. */
    std::size_t _written;
};

}


// Реализация

// Открытые

/**
 * @brief Возвращает слот, в который пишется образ.
 * @return Раздел флеш-памяти или @c nullptr, если в таблице разделов нет
 *         слотов прошивки.
 */
const esp_partition_t *moka::firmware::update::partition() const
{
    return _partition;
}

/**
 * @brief Возвращает размер образа, заданный begin().
 * @return Размер, байты; 0 — размер не известен.
 */
std::size_t moka::firmware::update::size() const
{
    return _size;
}

/**
 * @brief Возвращает, сколько байтов образа записано.
 * @return Байты.
 */
std::size_t moka::firmware::update::written() const
{
    return _written;
}
