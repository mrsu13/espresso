/**
 * @file moka_log_properties.h
 * @brief Объявление свойств журнала moka::log::properties.
 */

/**
 * @file moka_log_properties.cpp
 * @brief Свойства журнала: отладочные сообщения и метки модулей.
 */

#include "moka_log_properties.h"

// Справка свойств — как справка слов ff: с её переводами и списком слов
// для раздела «Смотрите также» (FF_SEE_ALSO()). ff.h есть и у FatFs из
// ESP-IDF, поэтому главный заголовок ff — по пути от src/3rdparty.
#include <ff/src/ff.h>
#include <ff_tr.h>

#include <algorithm>
#include <string>


namespace moka::log::p
{

/** @brief Самый длинный список меток, байты. */
constexpr std::size_t MAX_TAGS_SIZE = 127;

/**
 * @brief Проверяет список меток для свойства @c log.debug.tags.
 * @param tags Список.
 * @return @c true, если он не длиннее @c MAX_TAGS_SIZE байтов, а в метках
 *         только латинские буквы, цифры, @c _ и @c -.
 */
bool is_tags(const std::string &tags)
{
    return tags.size() <= moka::log::p::MAX_TAGS_SIZE
           && std::all_of(tags.begin(), tags.end(),
                          [](char c)
                          {
                              return c == ' ' || c == '_' || c == '-' || (c >= '0' && c <= '9')
                                     || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
                          });
}

}


/**
 * @class moka::log::properties
 * @brief Свойства журнала (раздел 7.11 документа об устройстве).
 *
 * Метка выбрана, если отладка включена и метка есть в списке или список
 * пуст. У выбранной метки в журнал во флеш-памяти пишутся и отладочные
 * сообщения, а на экран выводятся и отладочные, и сведения; у остальных
 * в журнал идут сведения, предупреждения и ошибки, а на экран —
 * предупреждения и ошибки. Значения берёт moka::log::journal, а новые ей
 * передают обработчики изменения, которые она задаёт.
 */

moka::property<bool> moka::log::properties::debug_enabled{
    {.name = "log.debug.enabled",
     .manual =
         "( -- p )" FF_SEE_ALSO("log.debug.tags .log pr!") "  "
         FF_TR_EN("Debug messages\n"
                  "With `true` the modules of *log.debug.tags* write their debug messages to the "
                  "log and show them on the screen and the serial console, together with their "
                  "info messages. *true log.debug.enabled pr!* turns it on; `false`, the "
                  "default, turns it off.")
             FF_TR_RU("Отладочные сообщения\n"
                      "При `true` модули *log.debug.tags* пишут в журнал свои отладочные "
                      "сообщения и выводят их на экран и в последовательный порт вместе со "
                      "сведениями. Включает *true log.debug.enabled pr!*; `false`, по "
                      "умолчанию, — выключает."),
     .requires_restart = false},
    false};

moka::property<std::string> moka::log::properties::debug_tags{
    {.name = "log.debug.tags",
     .manual =
         "( -- p )" FF_SEE_ALSO("log.debug.enabled .log pr!") "  "
         FF_TR_EN("Debug tags\n"
                  "The tags of the modules whose debug messages *log.debug.enabled* turns on, "
                  "separated by spaces; empty, the default, means all. Moka's tags: `app`, "
                  "`button`, `clock`, `config`, `firmware`, `log`, `property`, `ps2`, `sdcard`, "
                  "`shell`, `station`, `test`, `ulp`, `upgrade`, `vt`. The PS/2 loader `ulp` writes 20 "
                  "debug lines at every start; *\"vt shell\" log.debug.tags pr!* keeps only the "
                  "terminal and the shell.")
             FF_TR_RU("Метки отладки\n"
                      "Метки модулей через пробел, у которых *log.debug.enabled* включает "
                      "отладочные сообщения; пусто, по умолчанию, — у всех. Метки Moka: `app`, "
                      "`button`, `clock`, `config`, `firmware`, `log`, `property`, `ps2`, "
                      "`sdcard`, `shell`, `station`, `test`, `ulp`, `upgrade`, `vt`. Загрузчик программы "
                      "PS/2 `ulp` пишет 20 отладочных строк при каждом запуске; "
                      "*\"vt shell\" log.debug.tags pr!* оставляет только терминал и "
                      "оболочку."),
     .requires_restart = false},
    std::string{}, &moka::log::p::is_tags};
