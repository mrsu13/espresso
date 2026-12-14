#pragma once

#include <array>
#include <cstddef>
#include <string_view>


namespace moka
{

/**
 * @brief Размер ключа NVS вместе с нулевым байтом — @c NVS_KEY_NAME_MAX_SIZE:
 *        в ключе не больше 15 знаков.
 */
constexpr std::size_t PROPERTY_KEY_SIZE = 16;

std::array<char, moka::PROPERTY_KEY_SIZE> property_key(std::string_view name);

}
