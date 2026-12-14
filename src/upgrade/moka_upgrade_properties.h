#pragma once

#include "moka_property.h"

#include <string>


namespace moka::upgrade
{

class properties
{

public:

    properties() = delete;

    /**
     * @brief Адрес @c http:// образа прошивки, по которому плата проверяет
     *        обновления; пустой — обновлений нет (свойство @c upgrade.url).
     */
    static moka::property<std::string> url;

    /**
     * @brief Как часто, в часах, плата проверяет обновления, пока Wi-Fi
     *        подключён; 0 — только словом @c upgrade-check (свойство
     *        @c upgrade.check.interval).
     */
    static moka::property<int> check_interval;

    /**
     * @brief Ставить ли новую прошивку самой (@c true) или только сообщать,
     *        что она есть (свойство @c upgrade.auto.enabled).
     */
    static moka::property<bool> auto_enabled;
};

}
