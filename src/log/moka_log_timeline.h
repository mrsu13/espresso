#pragma once

#include "moka_log_clock_event.h"

#include <cstdint>
#include <optional>


namespace moka::log
{

/** @brief Начало шкалы журнала, 2026-01-01 00:00 UTC, — время Unix, секунды. */
constexpr std::int64_t EPOCH_UNIX_SECONDS = 1767225600;

/** @brief Сдвиг часов, о котором журнал делает запись: больше секунды, микросекунды. */
constexpr std::uint64_t CLOCK_STEP_US = 1000000;

class timeline
{

public:

    timeline();

    void start(std::uint64_t last, std::optional<std::uint64_t> wall, std::uint64_t uptime);
    std::uint64_t now(std::uint64_t uptime);
    std::optional<moka::log::clock_event> set_wall(std::uint64_t wall, std::uint64_t uptime);
    inline bool is_dated() const;

private:

    std::uint64_t peek(std::uint64_t uptime) const;

    /** @brief Время журнала в опорный миг. */
    std::uint64_t _anchor_log;

    /** @brief Время от запуска платы в опорный миг, микросекунды. */
    std::uint64_t _anchor_uptime;

    /** @brief Время последней записи; следующая будет позже. */
    std::uint64_t _last;

    /** @brief Время журнала — настоящее время: плата его знает. */
    bool _is_dated;
};

}


// Реализация

// Открытые

/**
 * @brief Говорит, настоящее ли время у журнала.
 * @return @c true, если плата знает время, и время журнала — настоящее.
 */
bool moka::log::timeline::is_dated() const
{
    return _is_dated;
}
