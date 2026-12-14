#pragma once

#include "moka_upgrade_verdict.h"

#include <string>
#include <string_view>


namespace moka::upgrade
{

struct board_versions
{
    moka::upgrade::verdict judge(std::string_view project, std::string_view version) const;

    /** @brief Имя проекта работающей прошивки: @c moka. */
    std::string project;

    /** @brief Версия работающей прошивки: <tt>0.1.1-a3ab0db</tt>. */
    std::string running;

    /**
     * @brief Версия прошивки, которую загрузчик запустит при следующем
     *        перезапуске, если она не работающая; пусто — такой нет.
     */
    std::string next;

    /**
     * @brief Версия прошивки, которая работала «на пробу» и себя не
     *        подтвердила; пусто — такой нет.
     */
    std::string failed;
};

}
