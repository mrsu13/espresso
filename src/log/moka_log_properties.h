#pragma once

#include "moka_property.h"

#include <string>


namespace moka::log
{

class properties
{

public:

    properties() = delete;

    /**
     * @brief Отладочные сообщения включены — у меток @c debug_tags
     *        (свойство @c log.debug.enabled).
     */
    static moka::property<bool> debug_enabled;

    /**
     * @brief Метки модулей через пробел, у которых отладочные сообщения
     *        включены; пусто — у всех (свойство @c log.debug.tags).
     */
    static moka::property<std::string> debug_tags;
};

}
