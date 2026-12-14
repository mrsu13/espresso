#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>


namespace moka::log
{

/** @brief Заголовок сектора журнала, байты. */
constexpr std::size_t SECTOR_HEADER_SIZE = 20;

/** @brief Метка сектора журнала: байты @c MLOG. */
constexpr std::uint32_t SECTOR_MAGIC = 0x474F4C4DU;

/** @brief Версия формата журнала. */
constexpr std::uint8_t FORMAT_VERSION = 1;

struct sector_header
{
    void encode(std::span<std::uint8_t, moka::log::SECTOR_HEADER_SIZE> bytes) const;
    static std::optional<moka::log::sector_header> decode(std::span<const std::uint8_t> bytes);

    /**
     * @brief Сборка прошивки, которая пишет журнал: первые 4 байта
     *        @c app_elf_sha256 её описания.
     */
    std::uint32_t build = 0;

    /** @brief Номер сектора: у каждого нового на 1 больше. */
    std::uint32_t number = 0;
};

}
