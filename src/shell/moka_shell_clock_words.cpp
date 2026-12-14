/**
 * @file moka_shell_clock_words.h
 * @brief Объявление слов часов moka::shell::clock_words.
 */

/**
 * @file moka_shell_clock_words.cpp
 * @brief Слова Форта для часов: вывести время и поставить часы.
 */

#include "moka_shell_clock_words.h"

#include "moka_clock_local_time.h"
#include "moka_clock_service.h"
#include "moka_shell_forth.h"
#include "moka_vt_utf8.h"

#include <esp_timer.h>

#include <array>
#include <cinttypes>
#include <cstdio>
#include <optional>
#include <string>


namespace moka::shell::p
{

/** @brief Код исключения «неверный числовой аргумент» по стандарту Forth. */
constexpr std::int64_t INVALID_ARGUMENT = -24;

/** @brief Код исключения «ошибка ввода-вывода файла» по стандарту Forth. */
constexpr std::int64_t FILE_IO_ERROR = -37;

}


/**
 * @class moka::shell::clock_words
 * @brief Слова Форта для часов (раздел 7.12 документа об устройстве).
 *
 * @c .clock выводит местные дату и время и откуда плата их знает,
 * @c clock! ставит часы. Часы — служба moka::clock::service; её даёт
 * оболочка moka::shell::forth — контекст движка.
 */

const ff_native_word_t moka::shell::clock_words::WORDS[] = {
    FF_NATIVE(".clock", &moka::shell::clock_words::dot_clock,
              "( -- )" FF_SEE_ALSO("clock! time.zone ntp.server1 .log") "  "
              FF_TR_EN("Show the clock\n"
                       "Shows the date and time in *time.zone* and where the board got them: "
                       "from a time server (SNTP) once Wi-Fi connected, from *clock!*, or kept "
                       "through a restart. The board has no battery clock: after a power cut it "
                       "doesn't know the time until a time server answers, and then *.clock* "
                       "shows the time since the start."),
              FF_TR_RU("Вывести часы\n"
                       "Выводит дату и время в поясе *time.zone* и откуда плата их знает: от "
                       "сервера времени (SNTP), когда подключился Wi-Fi, от *clock!* или часы "
                       "пережили перезапуск. Часов с батарейкой у платы нет: после пропадания "
                       "питания она не знает времени, пока не ответит сервер времени, и тогда "
                       "*.clock* выводит время от запуска.")),
    FF_NATIVE("clock!", &moka::shell::clock_words::clock_store,
              "( str -- )" FF_SEE_ALSO(".clock time.zone .log") "  "
              FF_TR_EN("Set the clock\n"
                       "Sets the clock to the date and time *str* in *time.zone*: "
                       "*\"2026-12-14 15:30\" clock!*, seconds may be added: "
                       "`\"2026-12-14 15:30:05\"`. The year is from 2026 to 2099. A time "
                       "server, if Wi-Fi is connected, corrects the clock at its next check."),
              FF_TR_RU("Поставить часы\n"
                       "Ставит часы на дату и время *str* в поясе *time.zone*: "
                       "*\"2026-12-14 15:30\" clock!*, можно с секундами — "
                       "`\"2026-12-14 15:30:05\"`. Год — с 2026 по 2099. Сервер времени, если "
                       "Wi-Fi подключён, поправит часы при следующей сверке.")),
    FF_NATIVE_END,
};


// Открытые

/**
 * @brief Добавляет слова часов в словарь движка.
 *
 * Контекст движка (ff_platform_t::context) должен быть оболочкой
 * moka::shell::forth.
 *
 * @param ff Движок.
 * @return @c FF_OK или ошибка ff_register().
 */
ff_error_t moka::shell::clock_words::register_words(ff_t *ff)
{
    return ff_register(ff, WORDS);
}


// Закрытые

/**
 * @brief Слово @c .clock ( -- ): выводит дату, время и откуда они.
 * @param ff Движок.
 */
void moka::shell::clock_words::dot_clock(ff_t *ff)
{
    moka::shell::forth &forth = shell(ff);
    const std::optional<std::int64_t> now = moka::clock::service::now_us();
    std::array<char, 256> text{};
    if (!now)
    {
        const std::int64_t uptime_s = esp_timer_get_time() / 1000000;
        std::snprintf(text.data(), text.size(),
                      FF_TR(ff,
                            FF_TR_EN("The time is unknown: the board learns it from a time "
                                     "server once Wi-Fi connects, or set it with "
                                     "\"2026-12-14 15:30\" clock!. Since the start: "
                                     "%02" PRId64 ":%02d:%02d.\n"),
                            FF_TR_RU("Время не известно: плата узнает его у сервера времени, "
                                     "когда подключится Wi-Fi, или задайте его — "
                                     "\"2026-12-14 15:30\" clock!. От запуска прошло "
                                     "%02" PRId64 ":%02d:%02d.\n")),
                      uptime_s / 3600, static_cast<int>(uptime_s / 60 % 60),
                      static_cast<int>(uptime_s % 60));
        forth.write(text.data());
        return;
    }

    std::string when;
    moka::clock::local_time::format(*now, true, when);
    // Миллисекунды часам не нужны: «.ммм» в конце убирается.
    when.resize(when.size() - 4);
    const std::string zone =
        moka::vt::utf8::printable(moka::clock::local_time::zone(*now / 1000000));
    const char *source = "";
    switch (forth.clock().source())
    {
    case moka::clock::source::sntp:
        source = FF_TR(ff, FF_TR_EN("from a time server (SNTP)"),
                       FF_TR_RU("от сервера времени (SNTP)"));
        break;
    case moka::clock::source::word:
        source = FF_TR(ff, FF_TR_EN("set by clock!"), FF_TR_RU("задано словом clock!"));
        break;
    case moka::clock::source::kept:
    case moka::clock::source::unknown:
        source = FF_TR(ff, FF_TR_EN("kept through a restart"),
                       FF_TR_RU("часы пережили перезапуск"));
        break;
    }
    std::snprintf(text.data(), text.size(), "%s %s — %s.\n", when.c_str(), zone.c_str(), source);
    forth.write(text.data());
}

/**
 * @brief Слово @c clock! ( str -- ): ставит часы.
 *
 * Строка не того вида или даты нет — исключение −24, неверный аргумент.
 *
 * @param ff Движок.
 */
void moka::shell::clock_words::clock_store(ff_t *ff)
{
    const char *text = nullptr;
    if (!ff_pop_str(ff, &text))
        return;
    const std::optional<std::int64_t> seconds = moka::clock::local_time::parse(text);
    if (!seconds)
    {
        ff_throwf(ff, moka::shell::p::INVALID_ARGUMENT,
                  FF_TR(ff,
                        FF_TR_EN("Can't read the time \"%s\": write \"YYYY-MM-DD HH:MM\" or "
                                 "\"YYYY-MM-DD HH:MM:SS\", a year from 2026 to 2099."),
                        FF_TR_RU("Время \"%s\" не разобрать: нужно \"ГГГГ-ММ-ДД ЧЧ:ММ\" или "
                                 "\"ГГГГ-ММ-ДД ЧЧ:ММ:СС\", год — с 2026 по 2099.")),
                  moka::vt::utf8::printable(text).c_str());
        return;
    }
    if (!shell(ff).clock().set_time(*seconds))
        ff_throwf(ff, moka::shell::p::FILE_IO_ERROR, "%s",
                  FF_TR(ff, FF_TR_EN("The clock couldn't be set."),
                        FF_TR_RU("Часы не поставились.")));
}

/**
 * @brief Возвращает оболочку — контекст движка.
 * @param ff Движок.
 * @return Оболочка.
 */
moka::shell::forth &moka::shell::clock_words::shell(ff_t *ff)
{
    return *static_cast<moka::shell::forth *>(ff_context(ff));
}
