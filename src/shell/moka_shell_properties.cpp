/**
 * @file moka_shell_properties.h
 * @brief Объявление свойств оболочки moka::shell::properties.
 */

/**
 * @file moka_shell_properties.cpp
 * @brief Свойства оболочки — её настройки, которые помнятся после перезапуска.
 */

#include "moka_shell_properties.h"

#include "moka_vt_config.h"
#include "moka_vt_display.h"

// Справка свойств — как справка слов ff: с её переводами и списком слов
// для раздела «Смотрите также» (FF_SEE_ALSO()). ff.h есть и у FatFs из
// ESP-IDF, поэтому главный заголовок ff — по пути от src/3rdparty.
#include <ff/src/ff.h>
#include <ff_tr.h>

#include <algorithm>
#include <cctype>
#include <string>


namespace moka::shell::p
{

/**
 * @brief Проверяет номер видеорежима для свойства @c video.mode.
 * @param mode Номер.
 * @return @c true, если такой видеорежим есть в таблице moka::vt::display.
 */
bool is_video_mode(const int &mode)
{
    return mode >= 0 && mode < moka::vt::display::mode_count();
}

/**
 * @brief Проверяет код языка для свойства @c language.
 * @param code Код.
 * @return @c true, если на этом языке у ff есть тексты (ff_tr_langs()).
 */
bool is_language(const std::string &code)
{
    for (const char *const *lang = ff_tr_langs(); *lang; ++lang)
    {
        if (code == *lang)
            return true;
    }
    return false;
}

/**
 * @brief Проверяет имя сети для свойства @c wifi.network.
 * @param name Имя.
 * @return @c true, если имя не длиннее 32 байтов — столько его помещается в
 *         кадр Wi-Fi; пустое имя — сети нет.
 */
bool is_wifi_network(const std::string &name)
{
    return name.size() <= 32;
}

/**
 * @brief Проверяет пароль для свойства @c wifi.password.
 * @param password Пароль.
 * @return @c true, если пароль пустой — сеть открытая, — или в нём 8–63
 *         знака (пароль WPA), или 64 шестнадцатеричные цифры (сам ключ).
 */
bool is_wifi_password(const std::string &password)
{
    if (password.empty() || (password.size() >= 8 && password.size() <= 63))
        return true;
    return password.size() == 64
        && std::all_of(password.begin(), password.end(),
                       [](char c) { return std::isxdigit(static_cast<unsigned char>(c)) != 0; });
}

}


/**
 * @class moka::shell::properties
 * @brief Свойства оболочки (раздел 7.8 документа об устройстве).
 *
 * Каждое свойство — статический объект moka::property: его значение
 * помнится после перезапуска. Оболочка делает каждое свойство словом,
 * которое кладёт его описатель; слова @c pr@, @c pr! и @c pr-reset читают,
 * задают и сбрасывают свойство по описателю, а @c .pr выводит все
 * свойства. Как свойство действует, задаёт тот, кто им пользуется:
 * значение @c video.mode при запуске передаёт терминалу moka::app, а
 * значение @c language — движку ff moka::shell::forth, когда создаёт его;
 * новые значения сразу применяют обработчики изменения, которые задаёт
 * moka::shell::forth. Сеть и пароль Wi-Fi при запуске передаёт станции
 * Wi-Fi moka::app, а потом — слово @c wifi-connect: обработчиков изменения
 * у них нет, имя и пароль меняют по одному, и подключаться с половиной
 * новых значений было бы рано.
 */

moka::property<int> moka::shell::properties::video_mode{
    {.name = "video.mode",
     .manual =
         "( -- p )" FF_SEE_ALSO("pr! pr-reset .pr") "  "
         FF_TR_EN("Video mode\n"
                  "The terminal's video mode: the board starts in it, and *n video.mode pr!* "
                  "switches to mode *n* at once and keeps it. 0–3 are 640×480 with 16, 8, 4 and "
                  "2 colours, 4 and 5 are 800×600 with 4 and 2, 6 and 7 are 1024×768 with 2. "
                  "The screen is cleared. A mode whose image doesn't fit in memory gets a "
                  "lower image, with fewer rows, and the shell warns how many.")
             FF_TR_RU("Видеорежим\n"
                      "Видеорежим терминала: с ним плата запускается, а *n video.mode pr!* "
                      "сразу включает видеорежим *n* и запоминает его. 0–3 — 640×480 с 16, 8, "
                      "4 и 2 цветами, 4 и 5 — 800×600 с 4 и 2, 6 и 7 — 1024×768 с 2. Экран "
                      "очищается. Видеорежиму, чьё изображение не помещается в память, "
                      "достаётся изображение ниже — строк на экране меньше, — и оболочка "
                      "предупреждает, сколько их."),
     .requires_restart = false},
    moka::vt::DEFAULT_MODE, &moka::shell::p::is_video_mode};

moka::property<std::string> moka::shell::properties::language{
    {.name = "language",
     .manual =
         "( -- p )" FF_SEE_ALSO(".langs pr! pr-reset") "  "
         FF_TR_EN("Language\n"
                  "The language the shell shows its texts in — messages, *man* entries, the "
                  "editors' hints: a code *.langs* lists, `ru` or `en`. The shell starts in it, "
                  "and *\"en\" language pr!* switches at once and keeps it.")
             FF_TR_RU("Язык\n"
                      "Язык, на котором оболочка показывает свои тексты, — сообщения, справку "
                      "*man*, подсказки редакторов: код из списка *.langs*, `ru` или `en`. С "
                      "ним оболочка запускается, а *\"en\" language pr!* сразу переключает "
                      "язык и запоминает его."),
     .requires_restart = false},
    std::string{"ru"}, &moka::shell::p::is_language};

moka::property<std::string> moka::shell::properties::wifi_network{
    {.name = "wifi.network",
     .manual =
         "( -- p )" FF_SEE_ALSO("wifi.password wifi-connect .wifi pr!") "  "
         FF_TR_EN("Wi-Fi network\n"
                  "The name of the Wi-Fi network the board connects to: at start, unless the "
                  "name is empty, and with *wifi-connect*. *\"Home\" wifi.network pr!* sets it; "
                  "it is used from the next *wifi-connect* or start, and *wifi.network "
                  "pr-reset* stops the board connecting at start. The name is up to 32 bytes. "
                  "*.wifi* lists the networks the board hears.")
             FF_TR_RU("Сеть Wi-Fi\n"
                      "Имя сети Wi-Fi, к которой подключается плата: при запуске, если имя не "
                      "пустое, и словом *wifi-connect*. Задаёт его *\"Home\" wifi.network pr!*; "
                      "действует оно со следующего *wifi-connect* или запуска, а *wifi.network "
                      "pr-reset* отменяет подключение при запуске. Имя — до 32 байтов. Сети, "
                      "которые слышит плата, выводит *.wifi*."),
     .requires_restart = false},
    std::string{}, &moka::shell::p::is_wifi_network};

moka::property<std::string> moka::shell::properties::wifi_password{
    {.name = "wifi.password",
     .manual =
         "( -- p )" FF_SEE_ALSO("wifi.network wifi-connect pr!") "  "
         FF_TR_EN("Wi-Fi password\n"
                  "The password of network *wifi.network*: 8–63 characters, or empty for an "
                  "open network. It is kept, and *.pr* shows it, in plain text. It is used "
                  "from the next *wifi-connect* or start.")
             FF_TR_RU("Пароль Wi-Fi\n"
                      "Пароль сети *wifi.network*: 8–63 знака, а у открытой сети — пустой. Он "
                      "хранится и показывается в *.pr* открытым текстом. Действует он со "
                      "следующего *wifi-connect* или запуска."),
     .requires_restart = false},
    std::string{}, &moka::shell::p::is_wifi_password};
