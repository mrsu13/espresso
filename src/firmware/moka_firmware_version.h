#pragma once

#include <compare>
#include <optional>
#include <string_view>


namespace moka::firmware
{

struct version
{
    static std::optional<moka::firmware::version> parse(std::string_view text);

    auto operator<=>(const moka::firmware::version &other) const = default;

    /** @brief Первое число номера. */
    int major = 0;

    /** @brief Второе число номера. */
    int minor = 0;

    /** @brief Третье число номера. */
    int patch = 0;
};

}
