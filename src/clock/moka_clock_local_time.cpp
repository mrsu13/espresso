/**
 * @file moka_clock_local_time.h
 * @brief Объявление местного времени moka::clock::local_time.
 */

/**
 * @file moka_clock_local_time.cpp
 * @brief Местное время: разбор строки, которую набирают в @c clock!, и
 *        вывод даты и времени.
 */

#include "moka_clock_local_time.h"

#include <array>
#include <cstdio>
#include <ctime>


namespace moka::clock::p
{

/** @brief Микросекунд в секунде. */
constexpr std::int64_t US_PER_SECOND = 1000000;

/** @brief Самый ранний год, который принимает @c clock!: начало шкалы журнала. */
constexpr int MIN_YEAR = 2026;

/** @brief Самый поздний год, который принимает слово @c clock! — 2099. */
constexpr int MAX_YEAR = 2099;

/**
 * @brief Читает число из стольких-то цифр.
 * @param text Текст.
 * @param at Откуда; сдвигается за цифры.
 * @param digits Сколько цифр.
 * @return Число; пусто — цифр меньше.
 */
std::optional<int> read_number(std::string_view text, std::size_t &at, std::size_t digits)
{
    if (at + digits > text.size())
        return std::nullopt;
    int number = 0;
    for (std::size_t i = 0; i < digits; ++i)
    {
        const char c = text[at + i];
        if (c < '0' || c > '9')
            return std::nullopt;
        number = number * 10 + (c - '0');
    }
    at += digits;
    return number;
}

/**
 * @brief Пропускает знак.
 * @param text Текст.
 * @param at Где; сдвигается за знак.
 * @param c Знак.
 * @return @c true, если знак там есть.
 */
bool skip(std::string_view text, std::size_t &at, char c)
{
    if (at >= text.size() || text[at] != c)
        return false;
    ++at;
    return true;
}

}


/**
 * @class moka::clock::local_time
 * @brief Местное время — в поясе свойства @c time.zone, который библиотека
 *        C берёт из переменной окружения @c TZ (moka::clock::service).
 *
 * Время хранится в UTC, а местное — только то, что выводят и набирают
 * (раздел 7.12 документа об устройстве). Разбор и вывод от ESP-IDF не
 * зависят и проверяются на ПК.
 */


// Открытые

/**
 * @brief Разбирает местное время <tt>ГГГГ-ММ-ДД ЧЧ:ММ</tt> или
 *        <tt>ГГГГ-ММ-ДД ЧЧ:ММ:СС</tt>.
 *
 * Дата должна быть настоящей — 30 февраля не бывает, — а год — от 2026 до
 * 2099: раньше 2026 года шкала журнала не начинается. Час, который при
 * переходе на летнее время пропускают, библиотека C сдвигает.
 *
 * @param text Строка.
 * @return Время Unix, секунды; пусто — строка не такого вида или даты нет.
 */
std::optional<std::int64_t> moka::clock::local_time::parse(std::string_view text)
{
    std::size_t at = 0;
    const std::optional<int> year = moka::clock::p::read_number(text, at, 4);
    if (!year || !moka::clock::p::skip(text, at, '-'))
        return std::nullopt;
    const std::optional<int> month = moka::clock::p::read_number(text, at, 2);
    if (!month || !moka::clock::p::skip(text, at, '-'))
        return std::nullopt;
    const std::optional<int> day = moka::clock::p::read_number(text, at, 2);
    if (!day || !moka::clock::p::skip(text, at, ' '))
        return std::nullopt;
    const std::optional<int> hour = moka::clock::p::read_number(text, at, 2);
    if (!hour || !moka::clock::p::skip(text, at, ':'))
        return std::nullopt;
    const std::optional<int> minute = moka::clock::p::read_number(text, at, 2);
    if (!minute)
        return std::nullopt;
    std::optional<int> second = 0;
    if (moka::clock::p::skip(text, at, ':'))
        second = moka::clock::p::read_number(text, at, 2);
    if (!second || at != text.size())
        return std::nullopt;
    if (*year < moka::clock::p::MIN_YEAR || *year > moka::clock::p::MAX_YEAR || *month < 1
        || *month > 12 || *day < 1 || *day > 31 || *hour > 23 || *minute > 59 || *second > 59)
        return std::nullopt;

    std::tm fields{};
    fields.tm_year = *year - 1900;
    fields.tm_mon = *month - 1;
    fields.tm_mday = *day;
    fields.tm_hour = *hour;
    fields.tm_min = *minute;
    fields.tm_sec = *second;
    fields.tm_isdst = -1;
    const std::time_t seconds = std::mktime(&fields);
    // mktime() переносит лишние дни в следующий месяц: 30 февраля — не дата.
    if (seconds == static_cast<std::time_t>(-1) || fields.tm_mday != *day
        || fields.tm_mon != *month - 1)
        return std::nullopt;
    return static_cast<std::int64_t>(seconds);
}

/**
 * @brief Дописывает к тексту местные дату и время:
 *        <tt>2026-12-14 15:03:12.481</tt> или только время суток.
 * @param unix_us Время Unix, микросекунды.
 * @param with_date С датой.
 * @param text Куда дописать.
 */
void moka::clock::local_time::format(std::int64_t unix_us, bool with_date, std::string &text)
{
    std::int64_t seconds = unix_us / moka::clock::p::US_PER_SECOND;
    std::int64_t micros = unix_us % moka::clock::p::US_PER_SECOND;
    if (micros < 0)
    {
        micros += moka::clock::p::US_PER_SECOND;
        --seconds;
    }
    const std::time_t time = static_cast<std::time_t>(seconds);
    std::tm fields{};
    localtime_r(&time, &fields);
    // Без strftime(): с обходом ошибки кэша PSRAM ESP-IDF держит функции
    // времени библиотеки C в IRAM, и strftime() заняла бы там 2,9 КБ.
    std::array<char, 48> buffer{};
    if (with_date)
        std::snprintf(buffer.data(), buffer.size(), "%04d-%02d-%02d ", fields.tm_year + 1900,
                      fields.tm_mon + 1, fields.tm_mday);
    text += buffer.data();
    std::snprintf(buffer.data(), buffer.size(), "%02d:%02d:%02d.%03d", fields.tm_hour,
                  fields.tm_min, fields.tm_sec, static_cast<int>(micros / 1000));
    text += buffer.data();
}

/**
 * @brief Возвращает название пояса в этот миг: @c MSK, а летом у пояса с
 *        летним временем — его летнее название.
 * @param unix_seconds Время Unix, секунды.
 * @return Название из @c TZ.
 */
std::string moka::clock::local_time::zone(std::int64_t unix_seconds)
{
    const std::time_t time = static_cast<std::time_t>(unix_seconds);
    std::tm fields{};
    localtime_r(&time, &fields);
    const char *const name = tzname[fields.tm_isdst > 0 ? 1 : 0];
    return name ? std::string{name} : std::string{};
}
