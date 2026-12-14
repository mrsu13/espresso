#pragma once

#include "moka_property.h"

#include <array>
#include <cstddef>
#include <string>


namespace moka::clock
{

/** @brief Сколько серверов времени задают свойства. */
constexpr std::size_t NTP_SERVERS = 3;

class properties
{

public:

    properties() = delete;

    /** @brief Первый сервер времени (свойство @c ntp.server1). */
    static moka::property<std::string> ntp_server1;

    /** @brief Второй сервер времени (свойство @c ntp.server2). */
    static moka::property<std::string> ntp_server2;

    /** @brief Третий сервер времени (свойство @c ntp.server3). */
    static moka::property<std::string> ntp_server3;

    /** @brief Часовой пояс в виде POSIX TZ (свойство @c time.zone). */
    static moka::property<std::string> time_zone;

    static std::array<moka::property<std::string> *, moka::clock::NTP_SERVERS> ntp_servers();
};

}
