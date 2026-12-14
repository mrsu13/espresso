#pragma once

#include "moka_log_record.h"
#include "moka_log_ring.h"
#include "moka_log_site.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>


namespace moka::log
{

class printer
{

public:

    /** @brief Находит описатель вызова по номеру; @c nullptr — такого нет. */
    using resolve_fn = std::function<const moka::log::site *(std::uint32_t id)>;

    /** @brief Дописывает к тексту дату и время мига — времени Unix в микросекундах. */
    using format_time_fn = std::function<void(std::int64_t unix_us, std::string &text)>;

    /** @brief Принимает строку без перевода строки; @c false — вывод остановить. */
    using line_fn = std::function<bool(std::string_view line)>;

    printer(const moka::log::ring &ring, resolve_fn resolve, const moka::log::site &boot_site,
            const moka::log::site &clock_site, format_time_fn format_time);

    bool print(const line_fn &line, bool with_location) const;

private:

    std::optional<std::uint64_t> clock_wall(const moka::log::record &record) const;
    void append_time(std::uint64_t wall, std::string &text) const;

    /** @brief Журнал. */
    const moka::log::ring &_ring;

    /** @brief Поиск описателя вызова по номеру. */
    resolve_fn _resolve;

    /** @brief Описатель записи о запуске: она начинает запуск. */
    const moka::log::site *_boot_site;

    /** @brief Описатель записи о часах: часы поставили. */
    const moka::log::site *_clock_site;

    /** @brief Вывод даты и времени в поясе платы. */
    format_time_fn _format_time;
};

}
