#pragma once

#include "moka_log_record_error.h"
#include "moka_log_record_header.h"
#include "moka_log_value.h"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>


namespace moka::log
{

struct record
{
    [[nodiscard]] std::size_t encode(std::span<std::uint8_t> bytes) const;
    [[nodiscard]] static std::expected<moka::log::record, moka::log::record_error> decode(
        std::span<const std::uint8_t> bytes, std::span<moka::log::value> values);

    /** @brief Заголовок; @c size и @c n_values encode() считает сама. */
    moka::log::record_header header;

    /** @brief Значения — аргументы строки формата по порядку. */
    std::span<const moka::log::value> values;
};

}
