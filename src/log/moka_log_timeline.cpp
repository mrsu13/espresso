/**
 * @file moka_log_timeline.h
 * @brief Объявление шкалы времени журнала moka::log::timeline.
 */

/**
 * @file moka_log_timeline.cpp
 * @brief Шкала времени журнала: одна, без шагов назад, с настоящим
 *        временем, когда плата его знает.
 */

#include "moka_log_timeline.h"

#include <algorithm>


/**
 * @class moka::log::timeline
 * @brief Шкала времени журнала: микросекунды от 2026-01-01 00:00 UTC
 *        (раздел 7.12 документа об устройстве).
 *
 * Когда плата знает время, время журнала — настоящее время. Пока не знает
 * — после включения, до ответа сервера времени, — оно продолжает время
 * последней записи: шкала у журнала одна, и время на ней назад не идёт.
 * Когда часы ставят (set_wall()), время журнала догоняет настоящее, а
 * журнал делает запись о часах: по ней moka::log::printer находит
 * настоящее время записей, сделанных раньше. Если часы ушли назад, время
 * журнала их не ждёт: оно идёт дальше, а запись о часах говорит, на
 * сколько оно впереди.
 *
 * Время журнала отсчитывается от опорного мига по времени от запуска
 * платы, а не по часам: так шкала не зависит от того, как и когда часы
 * ставят. Шкала не знает о задачах: её вызовы упорядочивает
 * moka::log::journal.
 */


// Открытые

/**
 * @brief Создаёт шкалу; до start() время журнала — время от запуска.
 */
moka::log::timeline::timeline()
    : _anchor_log{0}
    , _anchor_uptime{0}
    , _last{0}
    , _is_dated{false}
{
}

/**
 * @brief Начинает шкалу после запуска платы.
 * @param last Время последней записи журнала; 0 — записей не было.
 * @param wall Настоящее время, микросекунды от 2026-01-01 00:00 UTC, если
 *        плата его знает: часы пережили программный перезапуск.
 * @param uptime Время от запуска платы, микросекунды.
 */
void moka::log::timeline::start(std::uint64_t last, std::optional<std::uint64_t> wall,
                                std::uint64_t uptime)
{
    _last = last;
    _anchor_uptime = uptime;
    _anchor_log = wall ? std::max(*wall, last + 1) : last + 1;
    _is_dated = wall.has_value();
}

/**
 * @brief Возвращает время для новой записи.
 * @param uptime Время от запуска платы, микросекунды.
 * @return Время журнала; каждое следующее позже прежнего.
 */
std::uint64_t moka::log::timeline::now(std::uint64_t uptime)
{
    _last = peek(uptime);
    return _last;
}

/**
 * @brief Говорит шкале, что часы поставили.
 *
 * Время журнала догоняет настоящее; назад оно не идёт. О первой постановке
 * часов после запуска и о сдвиге больше @c CLOCK_STEP_US журнал делает
 * запись: тогда возвращается событие, а время журнала до постановки
 * достаётся этой записи.
 *
 * @param wall Настоящее время, микросекунды от 2026-01-01 00:00 UTC.
 * @param uptime Время от запуска платы, микросекунды.
 * @return Событие для записи о часах или пусто — записывать нечего.
 */
std::optional<moka::log::clock_event> moka::log::timeline::set_wall(std::uint64_t wall,
                                                                   std::uint64_t uptime)
{
    const std::uint64_t log_time = peek(uptime);
    const std::uint64_t step = wall > log_time ? wall - log_time : log_time - wall;
    const bool is_news = !_is_dated || step > moka::log::CLOCK_STEP_US;
    if (wall >= log_time)
    {
        _anchor_log = wall;
        _anchor_uptime = uptime;
    }
    _is_dated = true;
    if (!is_news)
        return std::nullopt;
    _last = log_time;
    return moka::log::clock_event{.log_time = log_time, .wall_time = wall};
}


// Закрытые

/**
 * @brief Возвращает время журнала, не делая записи.
 * @param uptime Время от запуска платы, микросекунды.
 * @return Время журнала: от опорного мига, но позже последней записи.
 */
std::uint64_t moka::log::timeline::peek(std::uint64_t uptime) const
{
    const std::uint64_t elapsed = uptime > _anchor_uptime ? uptime - _anchor_uptime : 0;
    return std::max(_anchor_log + elapsed, _last + 1);
}
