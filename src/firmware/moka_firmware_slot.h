#pragma once

#include "moka_firmware_slot_state.h"

#include <esp_app_desc.h>
#include <esp_partition.h>

#include <vector>


namespace moka::firmware
{

class slot
{

public:

    static std::vector<moka::firmware::slot> all();
    static bool confirm_running();

    inline const char *label() const;
    inline moka::firmware::slot_state state() const;
    inline const esp_app_desc_t &app() const;

private:

    slot(const esp_partition_t *partition, moka::firmware::slot_state state,
         const esp_app_desc_t &app);

    static moka::firmware::slot examine(const esp_partition_t *partition,
                                        const esp_partition_t *running,
                                        const esp_partition_t *boot);

    /** @brief Раздел флеш-памяти слота. */
    const esp_partition_t *_partition;

    /** @brief Что в слоте. */
    moka::firmware::slot_state _state;

    /** @brief Описание прошивки в слоте; у пустого слота — нули. */
    esp_app_desc_t _app;
};

}


// Реализация

// Открытые

/**
 * @brief Возвращает имя слота из таблицы разделов.
 * @return Имя: @c ota_0 или @c ota_1.
 */
const char *moka::firmware::slot::label() const
{
    return _partition->label;
}

/**
 * @brief Возвращает, что в слоте.
 * @return Состояние.
 */
moka::firmware::slot_state moka::firmware::slot::state() const
{
    return _state;
}

/**
 * @brief Возвращает описание прошивки в слоте: имя проекта, версию,
 *        контрольную сумму программы.
 * @return Описание; у пустого слота — нули.
 */
const esp_app_desc_t &moka::firmware::slot::app() const
{
    return _app;
}
