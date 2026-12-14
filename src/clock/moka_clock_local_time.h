#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>


namespace moka::clock
{

class local_time
{

public:

    local_time() = delete;

    static std::optional<std::int64_t> parse(std::string_view text);
    static void format(std::int64_t unix_us, bool with_date, std::string &text);
    static std::string zone(std::int64_t unix_seconds);
};

}
