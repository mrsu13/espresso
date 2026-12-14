#pragma once

#include "moka_log_storage.h"
#include "moka_non_copyable.h"

#include <esp_partition.h>

#include <cstddef>
#include <cstdint>
#include <span>


namespace moka::log
{

/**
 * @brief Тип раздела журнала в таблице разделов — свой: типы 0x40–0xFE ESP-IDF оставляет
 *        программам, а незанятые подтипы данных — себе.
 */
constexpr esp_partition_type_t PARTITION_TYPE = static_cast<esp_partition_type_t>(0x40);

/** @brief Подтип раздела журнала: в своём типе подтип выбирает сама программа. */
constexpr esp_partition_subtype_t PARTITION_SUBTYPE = static_cast<esp_partition_subtype_t>(0x00);

/** @brief Имя раздела журнала в таблице разделов. */
constexpr const char *PARTITION_LABEL = "log";

class partition_storage final : public moka::log::storage, moka::non_copyable
{

public:

    partition_storage();

    inline bool is_found() const;

    std::size_t size() const override;
    bool read(std::size_t offset, std::span<std::uint8_t> bytes) const override;
    bool write(std::size_t offset, std::span<const std::uint8_t> bytes) override;
    bool erase_sector(std::size_t sector) override;

private:

    /** @brief Раздел журнала; @c nullptr — в таблице разделов его нет. */
    const esp_partition_t *_partition;
};

}


// Реализация

// Открытые

/**
 * @brief Говорит, есть ли раздел журнала.
 * @return @c true, если раздел нашёлся в таблице разделов.
 */
bool moka::log::partition_storage::is_found() const
{
    return _partition != nullptr;
}
