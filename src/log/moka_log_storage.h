#pragma once


/**
 * @file
 * @brief Место журнала во флеш-памяти moka::log::storage.
 */


#include <cstddef>
#include <cstdint>
#include <span>


namespace moka::log
{

/** @brief Сектор флеш-памяти: столько она стирает за раз, байты. */
constexpr std::size_t SECTOR_SIZE = 4096;

/**
 * @brief Место журнала: раздел флеш-памяти, в котором кольцо секторов
 *        (moka::log::ring) читает, пишет и стирает.
 *
 * У флеш-памяти запись только сбрасывает биты в 0, а в 1 их возвращает
 * стирание — сектора целиком. На плате место — раздел @c log
 * (moka::log::partition_storage), в проверках на ПК — память, которая
 * ведёт себя так же.
 */
class storage
{

public:

    virtual ~storage() = default;

    virtual std::size_t size() const = 0;
    [[nodiscard]] virtual bool read(std::size_t offset, std::span<std::uint8_t> bytes) const = 0;
    [[nodiscard]] virtual bool write(std::size_t offset, std::span<const std::uint8_t> bytes) = 0;
    [[nodiscard]] virtual bool erase_sector(std::size_t sector) = 0;
};

}


// Реализация

// Открытые

/**
 * @fn std::size_t moka::log::storage::size() const
 * @brief Возвращает размер места.
 * @return Байты; кратно @c SECTOR_SIZE.
 */

/**
 * @fn bool moka::log::storage::read(std::size_t offset, std::span<std::uint8_t> bytes) const
 * @brief Читает байты.
 * @param offset Откуда, от начала места.
 * @param bytes Куда; столько и читается.
 * @return @c true, если прочиталось.
 */

/**
 * @fn bool moka::log::storage::write(std::size_t offset, std::span<const std::uint8_t> bytes)
 * @brief Пишет байты — только в стёртое место.
 * @param offset Куда, от начала места.
 * @param bytes Что.
 * @return @c true, если записалось.
 */

/**
 * @fn bool moka::log::storage::erase_sector(std::size_t sector)
 * @brief Стирает сектор: все его байты становятся 0xFF.
 * @param sector Номер сектора от начала места.
 * @return @c true, если стёрлось.
 */
