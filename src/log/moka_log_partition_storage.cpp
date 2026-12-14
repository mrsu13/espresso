/**
 * @file moka_log_partition_storage.h
 * @brief Объявление места журнала в разделе флеш-памяти
 *        moka::log::partition_storage.
 */

/**
 * @file moka_log_partition_storage.cpp
 * @brief Место журнала — раздел @c log флеш-памяти.
 */

#include "moka_log_partition_storage.h"


/**
 * @class moka::log::partition_storage
 * @brief Место журнала — раздел @c log таблицы разделов (partitions.csv):
 *        48 КБ в конце флеш-памяти, данные своего подтипа.
 *
 * Таблицу разделов пишет только прошивка по USB, поэтому раздела может и
 * не быть — на плате, которую с ним ещё не прошивали. Тогда место пустое
 * (is_found()), и журнал не сохраняется (раздел 7.11 документа об
 * устройстве).
 */


// Открытые

/**
 * @brief Находит раздел журнала.
 */
moka::log::partition_storage::partition_storage()
    : _partition{esp_partition_find_first(ESP_PARTITION_TYPE_DATA, moka::log::PARTITION_SUBTYPE,
                                          moka::log::PARTITION_LABEL)}
{
}

/**
 * @brief Возвращает размер раздела.
 * @return Байты, кратно сектору; 0 — раздела нет.
 */
std::size_t moka::log::partition_storage::size() const
{
    return _partition ? _partition->size - _partition->size % moka::log::SECTOR_SIZE : 0;
}

/**
 * @brief Читает байты раздела.
 * @param offset Откуда, от начала раздела.
 * @param bytes Куда.
 * @return @c true, если прочиталось.
 */
bool moka::log::partition_storage::read(std::size_t offset, std::span<std::uint8_t> bytes) const
{
    return _partition
           && esp_partition_read(_partition, offset, bytes.data(), bytes.size()) == ESP_OK;
}

/**
 * @brief Пишет байты в раздел.
 * @param offset Куда, от начала раздела.
 * @param bytes Что.
 * @return @c true, если записалось.
 */
bool moka::log::partition_storage::write(std::size_t offset, std::span<const std::uint8_t> bytes)
{
    return _partition
           && esp_partition_write(_partition, offset, bytes.data(), bytes.size()) == ESP_OK;
}

/**
 * @brief Стирает сектор раздела.
 * @param sector Номер сектора от начала раздела.
 * @return @c true, если стёрлось.
 */
bool moka::log::partition_storage::erase_sector(std::size_t sector)
{
    return _partition
           && esp_partition_erase_range(_partition, sector * moka::log::SECTOR_SIZE,
                                        moka::log::SECTOR_SIZE)
                  == ESP_OK;
}
