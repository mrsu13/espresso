/**
 * @file moka_upgrade_properties.h
 * @brief Объявление свойств обновления прошивки moka::upgrade::properties.
 */

/**
 * @file moka_upgrade_properties.cpp
 * @brief Свойства обновления прошивки: адрес, как часто проверять и ставить
 *        ли самой.
 */

#include "moka_upgrade_properties.h"

// Справка свойств — как справка слов ff: с её переводами и списком слов
// для раздела «Смотрите также» (FF_SEE_ALSO()). ff.h есть и у FatFs из
// ESP-IDF, поэтому главный заголовок ff — по пути от src/3rdparty.
#include <ff/src/ff.h>
#include <ff_tr.h>

#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>


namespace moka::upgrade::p
{

/** @brief Самый длинный адрес обновлений, байты. */
constexpr std::size_t MAX_URL_SIZE = 255;

/** @brief Самый долгий промежуток между проверками обновлений, часы: год. */
constexpr int MAX_CHECK_INTERVAL = 8760;

/**
 * @brief Проверяет адрес для свойства @c upgrade.url.
 * @param url Адрес.
 * @return @c true, если адрес пустой — обновлений нет — или начинается с
 *         @c http:// (без учёта регистра) и не длиннее
 *         @c MAX_URL_SIZE байтов: TLS в сборке нет, подлинность образа
 *         проверяет подпись.
 */
bool is_url(const std::string &url)
{
    constexpr std::string_view SCHEME = "http://";
    if (url.empty())
        return true;
    return url.size() > SCHEME.size() && url.size() <= moka::upgrade::p::MAX_URL_SIZE
        && std::equal(SCHEME.begin(), SCHEME.end(), url.begin(),
                      [](char left, char right)
                      { return left == std::tolower(static_cast<unsigned char>(right)); });
}

/**
 * @brief Проверяет промежуток для свойства @c upgrade.check.interval.
 * @param hours Часы.
 * @return @c true, если от 0 до @c MAX_CHECK_INTERVAL.
 */
bool is_check_interval(const int &hours)
{
    return hours >= 0 && hours <= moka::upgrade::p::MAX_CHECK_INTERVAL;
}

}


/**
 * @class moka::upgrade::properties
 * @brief Свойства обновления прошивки (раздел 7.9 документа об устройстве).
 *
 * Значения берёт фоновая проверка обновлений moka::upgrade::service: при
 * запуске — сама, а новые значения ей передают обработчики изменения,
 * которые она задаёт. Ей же — и слову оболочки @c upgrade-check. Адрес по
 * умолчанию пустой: пока его не задали, плата обновлений не ищет.
 */

moka::property<std::string> moka::upgrade::properties::url{
    {.name = "upgrade.url",
     .manual =
         "( -- p )" FF_SEE_ALSO("upgrade-check upgrade.check.interval upgrade.auto.enabled pr!")
         "  "
         FF_TR_EN("Upgrade address\n"
                  "The `http://` address of the firmware image the board checks for upgrades — "
                  "*\"http://192.168.1.10:8000/moka.bin\" upgrade.url pr!*. While Wi-Fi is "
                  "connected, the board checks it about a minute after connecting and then every "
                  "*upgrade.check.interval* hours, and *upgrade-check* checks at once. Only Moka "
                  "with a higher version number than the running firmware is taken. Empty — no "
                  "upgrades.")
             FF_TR_RU("Адрес обновлений\n"
                      "Адрес `http://` образа прошивки, по которому плата проверяет обновления: "
                      "*\"http://192.168.1.10:8000/moka.bin\" upgrade.url pr!*. Пока Wi-Fi "
                      "подключён, плата проверяет его примерно через минуту после подключения "
                      "и затем раз в *upgrade.check.interval* часов, а *upgrade-check* — сразу. "
                      "Подходит только прошивка Moka с номером версии больше, чем у работающей. "
                      "Пустой адрес — обновлений нет."),
     .requires_restart = false},
    std::string{}, &moka::upgrade::p::is_url};

moka::property<int> moka::upgrade::properties::check_interval{
    {.name = "upgrade.check.interval",
     .manual =
         "( -- p )" FF_SEE_ALSO("upgrade.url upgrade-check pr!") "  "
         FF_TR_EN("Upgrade check interval, hours\n"
                  "How often, in hours, the board checks *upgrade.url* for new firmware while "
                  "Wi-Fi is connected; the first check comes about a minute after connecting. "
                  "0 — only *upgrade-check* checks. From 0 to 8760, 24 by default.")
             FF_TR_RU("Интервал проверки обновлений, часы\n"
                      "Как часто, в часах, плата проверяет, нет ли по адресу *upgrade.url* "
                      "новой прошивки, пока Wi-Fi подключён; первая проверка — примерно через "
                      "минуту после подключения. 0 — проверяет только *upgrade-check*. От 0 до "
                      "8760, по умолчанию 24."),
     .requires_restart = false},
    24, &moka::upgrade::p::is_check_interval};

moka::property<bool> moka::upgrade::properties::auto_enabled{
    {.name = "upgrade.auto.enabled",
     .manual =
         "( -- p )" FF_SEE_ALSO("upgrade.url upgrade-check .firmware pr!") "  "
         FF_TR_EN("Automatic upgrades\n"
                  "What the board does when it finds newer firmware at *upgrade.url*: with "
                  "`true` it downloads it into the free slot of the flash and checks it, and the "
                  "new firmware starts at the next restart; with `false` it only says that the "
                  "firmware is available. A scheduled check never restarts the board, while "
                  "*upgrade-check* restarts it into the new firmware at once. *false "
                  "upgrade.auto.enabled pr!* turns it off.")
             FF_TR_RU("Автоматическое обновление\n"
                      "Что делает плата, когда нашла по адресу *upgrade.url* новую прошивку: "
                      "при `true` загружает её в свободный слот флеш-памяти и проверяет, а "
                      "запустится новая прошивка при следующем перезапуске; при `false` только "
                      "сообщает, что прошивка есть. Проверка по расписанию плату не "
                      "перезапускает, а *upgrade-check* перезапускает её в новую прошивку сразу. "
                      "Выключает *false upgrade.auto.enabled pr!*."),
     .requires_restart = false},
    true};
