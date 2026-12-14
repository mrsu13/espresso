/**
 * @file moka_clock_properties.h
 * @brief Объявление свойств часов moka::clock::properties.
 */

/**
 * @file moka_clock_properties.cpp
 * @brief Свойства часов: серверы времени и часовой пояс.
 */

#include "moka_clock_properties.h"

// Справка свойств — как справка слов ff: с её переводами и списком слов
// для раздела «Смотрите также» (FF_SEE_ALSO()). ff.h есть и у FatFs из
// ESP-IDF, поэтому главный заголовок ff — по пути от src/3rdparty.
#include <ff/src/ff.h>
#include <ff_tr.h>

#include <algorithm>
#include <string>


namespace moka::clock::p
{

/** @brief Самое длинное имя сервера времени, байты. */
constexpr std::size_t MAX_SERVER_SIZE = 63;

/** @brief Самый длинный часовой пояс, байты. */
constexpr std::size_t MAX_ZONE_SIZE = 63;

/**
 * @brief Проверяет имя сервера для свойств @c ntp.server1 …
 *        @c ntp.server3.
 * @param server Имя.
 * @return @c true, если оно пустое — сервера нет — или не длиннее
 *         @c MAX_SERVER_SIZE байтов из латинских букв, цифр, точек и
 *         дефисов, как имя в DNS или адрес IPv4.
 */
bool is_server(const std::string &server)
{
    return server.size() <= moka::clock::p::MAX_SERVER_SIZE
           && std::all_of(server.begin(), server.end(),
                          [](char c)
                          {
                              return c == '.' || c == '-' || (c >= '0' && c <= '9')
                                     || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
                          });
}

/**
 * @brief Проверяет часовой пояс для свойства @c time.zone.
 * @param zone Пояс в виде POSIX TZ.
 * @return @c true, если в нём от 1 до @c MAX_ZONE_SIZE печатных знаков
 *         ASCII без пробелов.
 */
bool is_zone(const std::string &zone)
{
    return !zone.empty() && zone.size() <= moka::clock::p::MAX_ZONE_SIZE
           && std::all_of(zone.begin(), zone.end(), [](char c) { return c > ' ' && c < 0x7F; });
}

}


/**
 * @class moka::clock::properties
 * @brief Свойства часов (раздел 7.12 документа об устройстве).
 *
 * Значения берёт moka::clock::service: при запуске — сама, а новые ей
 * передают обработчики изменения, которые она задаёт.
 */

moka::property<std::string> moka::clock::properties::ntp_server1{
    {.name = "ntp.server1",
     .manual =
         "( -- p )" FF_SEE_ALSO("ntp.server2 ntp.server3 .clock pr!") "  "
         FF_TR_EN("Time server 1\n"
                  "The first server the board asks for the time (SNTP) once Wi-Fi connects; "
                  "`0.pool.ntp.org` by default. Empty — no server.")
             FF_TR_RU("Сервер времени 1\n"
                      "Первый сервер, у которого плата спрашивает время (SNTP), когда "
                      "подключился Wi-Fi; по умолчанию `0.pool.ntp.org`. Пусто — сервера нет."),
     .requires_restart = false},
    std::string{"0.pool.ntp.org"}, &moka::clock::p::is_server};

moka::property<std::string> moka::clock::properties::ntp_server2{
    {.name = "ntp.server2",
     .manual =
         "( -- p )" FF_SEE_ALSO("ntp.server1 ntp.server3 .clock pr!") "  "
         FF_TR_EN("Time server 2\n"
                  "The second time server; `1.pool.ntp.org` by default. Empty — no server.")
             FF_TR_RU("Сервер времени 2\n"
                      "Второй сервер времени; по умолчанию `1.pool.ntp.org`. Пусто — сервера "
                      "нет."),
     .requires_restart = false},
    std::string{"1.pool.ntp.org"}, &moka::clock::p::is_server};

moka::property<std::string> moka::clock::properties::ntp_server3{
    {.name = "ntp.server3",
     .manual =
         "( -- p )" FF_SEE_ALSO("ntp.server1 ntp.server2 .clock pr!") "  "
         FF_TR_EN("Time server 3\n"
                  "The third time server; `time.cloudflare.com` by default. Empty — no "
                  "server.")
             FF_TR_RU("Сервер времени 3\n"
                      "Третий сервер времени; по умолчанию `time.cloudflare.com`. Пусто — "
                      "сервера нет."),
     .requires_restart = false},
    std::string{"time.cloudflare.com"}, &moka::clock::p::is_server};

moka::property<std::string> moka::clock::properties::time_zone{
    {.name = "time.zone",
     .manual =
         "( -- p )" FF_SEE_ALSO(".clock clock! .log pr!") "  "
         FF_TR_EN("Time zone\n"
                  "The time zone of the dates and times the board shows and *clock!* takes, as "
                  "a POSIX TZ string: `MSK-3`, the default, is Moscow time, UTC+3 — the sign is "
                  "reversed. A zone with summer time gives the change rule: "
                  "`CET-1CEST,M3.5.0,M10.5.0/3`. The log keeps UTC.")
             FF_TR_RU("Часовой пояс\n"
                      "Пояс дат и времени, которые выводит плата и берёт *clock!*, в виде "
                      "POSIX TZ: `MSK-3`, по умолчанию, — московское время, UTC+3, — знак "
                      "обратный. У пояса с летним временем — правило перехода: "
                      "`CET-1CEST,M3.5.0,M10.5.0/3`. Журнал хранит UTC."),
     .requires_restart = false},
    std::string{"MSK-3"}, &moka::clock::p::is_zone};


// Открытые

/**
 * @brief Возвращает свойства серверов времени по порядку.
 * @return Свойства @c ntp.server1 … @c ntp.server3.
 */
std::array<moka::property<std::string> *, moka::clock::NTP_SERVERS>
moka::clock::properties::ntp_servers()
{
    return {&ntp_server1, &ntp_server2, &ntp_server3};
}
