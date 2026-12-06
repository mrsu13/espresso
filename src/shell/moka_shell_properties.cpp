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
 * moka::shell::forth.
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
