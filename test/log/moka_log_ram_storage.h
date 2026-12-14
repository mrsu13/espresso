#pragma once


/**
 * @file
 * @brief Место журнала в памяти для проверок moka::log::test::ram_storage.
 */


#include "moka_log_storage.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>


namespace moka::log::test
{

/**
 * @brief Место журнала в памяти: ведёт себя, как флеш-память, — запись
 *        только сбрасывает биты, стирание возвращает сектору 0xFF.
 *
 * Проверки читают и портят байты напрямую (bytes()) и считают стирания.
 */
class ram_storage : public moka::log::storage
{

public:

    inline explicit ram_storage(std::size_t sectors);

    inline std::size_t size() const override;
    inline bool read(std::size_t offset, std::span<std::uint8_t> bytes) const override;
    inline bool write(std::size_t offset, std::span<const std::uint8_t> bytes) override;
    inline bool erase_sector(std::size_t sector) override;

    inline std::vector<std::uint8_t> &bytes();
    inline int erases() const;

private:

    /** @brief Байты места. */
    std::vector<std::uint8_t> _bytes;

    /** @brief Сколько раз стирались сектора. */
    int _erases;
};

}


// Реализация

// Открытые

/**
 * @brief Создаёт стёртое место.
 * @param sectors Сколько секторов.
 */
moka::log::test::ram_storage::ram_storage(std::size_t sectors)
    : _bytes(sectors * moka::log::SECTOR_SIZE, 0xFF)
    , _erases{0}
{
}

/**
 * @brief Возвращает размер места.
 * @return Байты.
 */
std::size_t moka::log::test::ram_storage::size() const
{
    return _bytes.size();
}

/**
 * @brief Читает байты.
 * @param offset Откуда.
 * @param bytes Куда.
 * @return @c true, если байты есть.
 */
bool moka::log::test::ram_storage::read(std::size_t offset, std::span<std::uint8_t> bytes) const
{
    if (offset + bytes.size() > _bytes.size())
        return false;
    std::copy_n(_bytes.begin() + static_cast<std::ptrdiff_t>(offset), bytes.size(),
                bytes.begin());
    return true;
}

/**
 * @brief Пишет байты, как флеш-память: только сбрасывает биты.
 * @param offset Куда.
 * @param bytes Что.
 * @return @c true, если место есть.
 */
bool moka::log::test::ram_storage::write(std::size_t offset,
                                         std::span<const std::uint8_t> bytes)
{
    if (offset + bytes.size() > _bytes.size())
        return false;
    for (std::size_t i = 0; i < bytes.size(); ++i)
        _bytes[offset + i] &= bytes[i];
    return true;
}

/**
 * @brief Стирает сектор.
 * @param sector Номер сектора.
 * @return @c true, если сектор есть.
 */
bool moka::log::test::ram_storage::erase_sector(std::size_t sector)
{
    if ((sector + 1) * moka::log::SECTOR_SIZE > _bytes.size())
        return false;
    std::fill_n(_bytes.begin() + static_cast<std::ptrdiff_t>(sector * moka::log::SECTOR_SIZE),
                moka::log::SECTOR_SIZE, 0xFF);
    ++_erases;
    return true;
}

/**
 * @brief Возвращает байты места — чтобы испортить их.
 * @return Байты.
 */
std::vector<std::uint8_t> &moka::log::test::ram_storage::bytes()
{
    return _bytes;
}

/**
 * @brief Возвращает, сколько раз стирались сектора.
 * @return Стирания.
 */
int moka::log::test::ram_storage::erases() const
{
    return _erases;
}
