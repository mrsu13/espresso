#pragma once

#include "moka_clock_properties.h"
#include "moka_clock_source.h"
#include "moka_non_copyable.h"

#include <esp_event.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>

struct timeval;


namespace moka::clock
{

class service : moka::non_copyable
{

public:

    service();
    ~service();

    void start();
    inline moka::clock::source source() const;
    [[nodiscard]] bool set_time(std::int64_t unix_seconds);
    static std::optional<std::int64_t> now_us();

private:

    static void event_handler(void *arg, esp_event_base_t base, std::int32_t id, void *data);
    static void sync_handler(timeval *time);
    static void apply_zone(const std::string &zone);

    void start_sntp();
    void stop_sntp();
    void set_server(std::size_t index, const std::string &server);

    /** @brief Замок серверов и клиента SNTP. */
    std::mutex _mutex;

    /** @brief Копии свойств серверов: клиент SNTP хранит указатели на них. */
    std::array<std::string, moka::clock::NTP_SERVERS> _servers;

    /** @brief Клиент SNTP работает. */
    bool _is_sntp_running;

    /** @brief Откуда плата знает время. */
    std::atomic<moka::clock::source> _source;

    /** @brief Обработчик события «станция получила адрес»; @c nullptr — его нет. */
    esp_event_handler_instance_t _ip_handler;
};

}


// Реализация

// Открытые

/**
 * @brief Возвращает, откуда плата знает время.
 * @return Источник; @c unknown — не знает.
 */
moka::clock::source moka::clock::service::source() const
{
    return _source;
}
