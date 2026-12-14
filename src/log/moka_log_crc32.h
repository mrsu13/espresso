#pragma once

#include <cstdint>
#include <span>


namespace moka::log
{

std::uint32_t crc32(std::span<const std::uint8_t> bytes);

}
