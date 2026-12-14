/**
 * @file moka_log_tags.h
 * @brief Объявление списка меток журнала moka::log::tags.
 */

/**
 * @file moka_log_tags.cpp
 * @brief Список меток модулей, отладка которых включена.
 */

#include "moka_log_tags.h"

#include <algorithm>


/**
 * @class moka::log::tags
 * @brief Список меток модулей — значение свойства @c log.debug.tags.
 *
 * Метки в строке разделены пробелами: <tt>"vt shell"</tt>. Пустой список
 * выбирает все метки (раздел 7.11 документа об устройстве). Меток,
 * которых нет в программе, список не проверяет: такая метка просто ничего
 * не выбирает.
 */


// Открытые

/**
 * @brief Разбирает список меток.
 * @param list Метки через пробелы; лишние пробелы не важны.
 */
moka::log::tags::tags(std::string_view list)
{
    std::size_t at = 0;
    while (at < list.size())
    {
        while (at < list.size() && list[at] == ' ')
            ++at;
        const std::size_t start = at;
        while (at < list.size() && list[at] != ' ')
            ++at;
        if (at > start)
            _tags.emplace_back(list.substr(start, at - start));
    }
}

/**
 * @brief Говорит, выбрана ли метка.
 * @param tag Метка модуля.
 * @return @c true, если метка есть в списке или список пуст.
 */
bool moka::log::tags::contains(std::string_view tag) const
{
    return _tags.empty() || std::find(_tags.begin(), _tags.end(), tag) != _tags.end();
}
