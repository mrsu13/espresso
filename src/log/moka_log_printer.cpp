/**
 * @file moka_log_printer.h
 * @brief Объявление вывода журнала moka::log::printer.
 */

/**
 * @file moka_log_printer.cpp
 * @brief Журнал строками: время, уровень, метка и сообщение.
 */

#include "moka_log_printer.h"

#include "moka_log_p.h"
#include "moka_log_render_message.h"
#include "moka_log_timeline.h"

#include <algorithm>
#include <utility>
#include <vector>


namespace moka::log::p
{

/** @brief Микросекунд в секунде. */
constexpr std::uint64_t US_PER_SECOND = 1000000;

}


/**
 * @class moka::log::printer
 * @brief Выводит журнал строками от старых записей к новым — для @c .log и
 *        @c log-save.
 *
 * Строка — время, буква уровня, метка и сообщение:
 * <tt>2026-12-14 15:03:12.481 I upgrade: Upgrade check of … failed: …</tt>;
 * для @c log-save — ещё файл и строка вызова в скобках. Текст сообщения
 * собирает moka::log::render_message() из строки формата описателя
 * вызова (moka::log::site).
 *
 * Время. Записи о запуске делят журнал на запуски. Датированная запись
 * (moka::log::record_header::is_dated) хранит настоящее время. Запись,
 * которую плата сделала, ещё не зная времени, хранит время журнала, и её
 * настоящее время находит первая запись о часах того же запуска: время
 * журнала и настоящее время в миг, когда часы поставили, — их разница
 * сдвигает все такие записи (раздел 7.12 документа об устройстве). Если
 * часы ушли назад, время журнала их не ждало, и записи после записи о
 * часах сдвигаются назад на столько же. Запуск, в котором часы так и не
 * поставили, датировать нечем: его записи выводятся со временем от
 * запуска — от записи о запуске, а если её уже нет, — от первой записи.
 * Поэтому журнал обходится дважды: сначала находятся записи о часах.
 *
 * Вывод не знает о задачах: журнал на время вывода держит
 * moka::log::journal.
 */


// Открытые

/**
 * @brief Создаёт вывод журнала.
 * @param ring Журнал; должен жить дольше вывода.
 * @param resolve Поиск описателя вызова по номеру.
 * @param boot_site Описатель записи о запуске.
 * @param clock_site Описатель записи о часах: значения — откуда время и
 *        настоящее время, 8 байтов микросекунд от 2026-01-01 00:00 UTC.
 * @param format_time Вывод даты и времени в поясе платы.
 */
moka::log::printer::printer(const moka::log::ring &ring, resolve_fn resolve,
                            const moka::log::site &boot_site,
                            const moka::log::site &clock_site, format_time_fn format_time)
    : _ring{ring}
    , _resolve{std::move(resolve)}
    , _boot_site{&boot_site}
    , _clock_site{&clock_site}
    , _format_time{std::move(format_time)}
{
}

/**
 * @brief Выводит журнал.
 * @param line Получатель строк.
 * @param with_location Дописывать к строке файл и строку вызова.
 * @return @c true, если вывел весь журнал; @c false — журнал не открыт
 *         или получатель остановил вывод.
 */
bool moka::log::printer::print(const line_fn &line, bool with_location) const
{
    // Сдвиг недатированных записей каждого запуска — по первой записи о
    // часах в нём; запуск 0 — записи до первой записи о запуске.
    std::vector<std::optional<std::int64_t>> first_shifts(1);
    const bool is_open = _ring.for_each(
        [this, &first_shifts](const moka::log::record &record)
        {
            const moka::log::site *const site = _resolve(record.header.site);
            if (site == _boot_site)
                first_shifts.emplace_back();
            else if (site == _clock_site && !first_shifts.back())
                if (const std::optional<std::uint64_t> wall = clock_wall(record))
                    first_shifts.back() = static_cast<std::int64_t>(*wall)
                                          - static_cast<std::int64_t>(record.header.timestamp);
            return true;
        });
    if (!is_open)
        return false;

    std::size_t run = 0;
    std::int64_t shift = 0;
    std::optional<std::uint64_t> run_start;
    std::string text;
    return _ring.for_each(
        [&](const moka::log::record &record)
        {
            const moka::log::site *const site = _resolve(record.header.site);
            const std::uint64_t timestamp = record.header.timestamp;
            if (site == _boot_site)
            {
                ++run;
                shift = 0;
                run_start = timestamp;
            }
            if (!run_start)
                run_start = timestamp;

            text.clear();
            const std::optional<std::uint64_t> wall =
                site == _clock_site ? clock_wall(record) : std::nullopt;
            const std::optional<std::int64_t> first_shift =
                run < first_shifts.size() ? first_shifts[run] : std::nullopt;
            if (wall)
            {
                shift = std::min<std::int64_t>(0, static_cast<std::int64_t>(*wall)
                                                      - static_cast<std::int64_t>(timestamp));
                append_time(*wall, text);
            }
            else if (record.header.is_dated)
                append_time(static_cast<std::uint64_t>(
                                std::max<std::int64_t>(0, static_cast<std::int64_t>(timestamp)
                                                              + shift)),
                            text);
            else if (first_shift)
                append_time(static_cast<std::uint64_t>(
                                std::max<std::int64_t>(0, static_cast<std::int64_t>(timestamp)
                                                              + *first_shift)),
                            text);
            else
                moka::log::p::append_elapsed(timestamp - std::min(timestamp, *run_start), text);

            text += ' ';
            text += moka::log::p::severity_letter(record.header.severity);
            text += ' ';
            if (!site)
            {
                text += "?: (unknown message)";
                return line(text);
            }
            text += site->tag;
            text += ": ";
            moka::log::render_message(site->format, record.values, text);
            if (with_location)
            {
                text += " (";
                text += site->file;
                text += ':';
                text += std::to_string(site->line);
                text += ')';
            }
            return line(text);
        });
}


// Закрытые

/**
 * @brief Возвращает настоящее время из записи о часах.
 * @param record Запись о часах.
 * @return Микросекунды от 2026-01-01 00:00 UTC; пусто — значения нет.
 */
std::optional<std::uint64_t> moka::log::printer::clock_wall(const moka::log::record &record) const
{
    if (record.values.size() < 2 || record.values[1].size != sizeof(std::uint64_t))
        return std::nullopt;
    return moka::log::p::load_le<std::uint64_t>(record.values[1].data);
}

/**
 * @brief Дописывает к тексту дату и время.
 * @param wall Микросекунды от 2026-01-01 00:00 UTC.
 * @param text Текст.
 */
void moka::log::printer::append_time(std::uint64_t wall, std::string &text) const
{
    const std::int64_t epoch_us =
        moka::log::EPOCH_UNIX_SECONDS * static_cast<std::int64_t>(moka::log::p::US_PER_SECOND);
    _format_time(epoch_us + static_cast<std::int64_t>(wall), text);
}
