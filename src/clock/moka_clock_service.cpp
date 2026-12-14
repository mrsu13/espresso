/**
 * @file moka_clock_service.h
 * @brief Объявление службы часов moka::clock::service.
 */

/**
 * @file moka_clock_service.cpp
 * @brief Служба часов: время от серверов времени (SNTP), часовой пояс и
 *        постановка часов словом.
 */

#include "moka_clock_service.h"

#include "moka_log.h"
#include "moka_log_journal.h"
#include "moka_log_timeline.h"

#include <esp_netif.h>
#include <esp_netif_sntp.h>
#include <sdkconfig.h>
#include <sys/time.h>

#include <cstdlib>
#include <ctime>


namespace
{

/** @brief Метка журнала файла: её берут макросы MOKA_LOGE … MOKA_LOGD (moka_log.h). */
constexpr const char *MOKA_LOG_TAG = "clock";

}


namespace moka::clock::p
{

/** @brief Микросекунд в секунде. */
constexpr std::int64_t US_PER_SECOND = 1000000;

/**
 * @brief Служба часов для обработчика синхронизации SNTP: у него нет
 *        своего аргумента.
 */
moka::clock::service *running_service = nullptr;

/**
 * @brief Переводит время Unix во время журнала.
 * @param unix_us Время Unix, микросекунды.
 * @return Микросекунды от 2026-01-01 00:00 UTC; раньше — 0.
 */
std::uint64_t to_log_time(std::int64_t unix_us)
{
    const std::int64_t epoch_us = moka::log::EPOCH_UNIX_SECONDS * moka::clock::p::US_PER_SECOND;
    return unix_us > epoch_us ? static_cast<std::uint64_t>(unix_us - epoch_us) : 0;
}

}


/**
 * @class moka::clock::service
 * @brief Служба часов (раздел 7.12 документа об устройстве).
 *
 * Часов с батарейкой у платы нет: после пропадания питания она не знает,
 * который час. Когда станция Wi-Fi получает адрес, служба запускает
 * клиент SNTP ESP-IDF (@c esp_netif_sntp) с серверами свойств
 * @c ntp.server1 … @c ntp.server3; он ставит часы и сверяет их раз в час.
 * Часы можно поставить и словом @c clock! (set_time()). О каждой
 * постановке часов служба говорит журналу (moka::log::journal::set_wall()):
 * журнал делает запись о часах.
 *
 * Часы ESP-IDF хранит в регистрах RTC: программный перезапуск — сбой,
 * перезапуск после обновления — их не сбрасывает, а пропадание питания и
 * кнопка K2 сбрасывают. Часовой пояс — свойство @c time.zone в виде POSIX
 * TZ: его берёт библиотека C из переменной окружения @c TZ.
 *
 * Новые значения свойств служба берёт сразу — их передают обработчики
 * изменения, которые она задаёт: новый пояс действует сразу, новые
 * серверы перезапускают клиент SNTP.
 */


// Открытые

/**
 * @brief Создаёт службу; работать она начинает в start().
 */
moka::clock::service::service()
    : _servers{}
    , _is_sntp_running{false}
    , _source{moka::clock::source::unknown}
    , _ip_handler{nullptr}
{
}

/**
 * @brief Останавливает службу: клиент SNTP и обработчик событий.
 *
 * Приложение живёт, пока работает плата, и на деле служба не
 * уничтожается.
 */
moka::clock::service::~service()
{
    if (_ip_handler)
        esp_event_handler_instance_unregister(IP_EVENT, IP_EVENT_STA_GOT_IP, _ip_handler);
    const std::lock_guard<std::mutex> guard{_mutex};
    stop_sntp();
    if (moka::clock::p::running_service == this)
        moka::clock::p::running_service = nullptr;
}

/**
 * @brief Запускает службу: часовой пояс, серверы времени и ожидание
 *        подключения Wi-Fi.
 *
 * Цикл событий ESP-IDF служба создаёт сама, если его ещё нет: Wi-Fi может
 * ещё не запускаться.
 */
void moka::clock::service::start()
{
    moka::clock::p::running_service = this;
    if (now_us())
        _source = moka::clock::source::kept;

    apply_zone(moka::clock::properties::time_zone.value());
    moka::clock::properties::time_zone.set_change_handler(
        [](const std::string &zone) { apply_zone(zone); });

    const std::array<moka::property<std::string> *, moka::clock::NTP_SERVERS> servers =
        moka::clock::properties::ntp_servers();
    {
        const std::lock_guard<std::mutex> guard{_mutex};
        for (std::size_t i = 0; i < servers.size(); ++i)
            _servers[i] = servers[i]->value();
    }
    for (std::size_t i = 0; i < servers.size(); ++i)
        servers[i]->set_change_handler([this, i](const std::string &server)
                                       { set_server(i, server); });

    esp_err_t error = esp_event_loop_create_default();
    if (error == ESP_ERR_INVALID_STATE)
        error = ESP_OK;
    if (error == ESP_OK)
        error = esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                                    &moka::clock::service::event_handler, this,
                                                    &_ip_handler);
    if (error != ESP_OK)
        MOKA_LOGW("The time servers won't be asked: %s.", esp_err_to_name(error));
}

/**
 * @brief Ставит часы: так их ставит слово @c clock! оболочки.
 *
 * Клиент SNTP, если он работает, при следующей сверке поставит часы
 * по-своему.
 *
 * @param unix_seconds Время Unix, секунды.
 * @return @c true, если часы поставились.
 */
bool moka::clock::service::set_time(std::int64_t unix_seconds)
{
    const timeval time{.tv_sec = static_cast<time_t>(unix_seconds), .tv_usec = 0};
    if (settimeofday(&time, nullptr) != 0)
        return false;
    _source = moka::clock::source::word;
    moka::log::journal::instance().set_wall(
        moka::clock::p::to_log_time(unix_seconds * moka::clock::p::US_PER_SECOND), "clock!");
    return true;
}

/**
 * @brief Возвращает настоящее время, если плата его знает.
 * @return Время Unix, микросекунды; пусто — часы показывают время раньше
 *         2026 года: их не ставили.
 */
std::optional<std::int64_t> moka::clock::service::now_us()
{
    timeval now{};
    gettimeofday(&now, nullptr);
    if (now.tv_sec < moka::log::EPOCH_UNIX_SECONDS)
        return std::nullopt;
    return static_cast<std::int64_t>(now.tv_sec) * moka::clock::p::US_PER_SECOND + now.tv_usec;
}


// Закрытые

/**
 * @brief Обработчик события «станция получила адрес»: запускает клиент
 *        SNTP; работает в задаче цикла событий ESP-IDF.
 * @param arg Служба часов.
 * @param base Источник события: @c IP_EVENT.
 * @param id Событие.
 * @param data Данные события.
 */
void moka::clock::service::event_handler(void *arg, esp_event_base_t base, std::int32_t id,
                                         void *data)
{
    static_cast<void>(base);
    static_cast<void>(id);
    static_cast<void>(data);
    moka::clock::service &service = *static_cast<moka::clock::service *>(arg);
    const std::lock_guard<std::mutex> guard{service._mutex};
    service.start_sntp();
}

/**
 * @brief Обработчик синхронизации SNTP: часы поставлены; работает в
 *        задаче TCP/IP.
 * @param time Новое время.
 */
void moka::clock::service::sync_handler(timeval *time)
{
    moka::clock::service *const service = moka::clock::p::running_service;
    if (!service || !time)
        return;
    service->_source = moka::clock::source::sntp;
    moka::log::journal::instance().set_wall(
        moka::clock::p::to_log_time(static_cast<std::int64_t>(time->tv_sec)
                                        * moka::clock::p::US_PER_SECOND
                                    + time->tv_usec),
        "SNTP");
}

/**
 * @brief Задаёт часовой пояс библиотеке C.
 * @param zone Пояс в виде POSIX TZ.
 */
void moka::clock::service::apply_zone(const std::string &zone)
{
    setenv("TZ", zone.c_str(), 1);
    tzset();
}

/**
 * @brief Запускает клиент SNTP с серверами свойств, если он не работает и
 *        серверы есть; @c _mutex уже взят.
 */
void moka::clock::service::start_sntp()
{
    if (_is_sntp_running)
        return;
    esp_sntp_config_t config{};
    config.smooth_sync = false;
    config.server_from_dhcp = false;
    config.wait_for_sync = false;
    config.start = true;
    config.sync_cb = &moka::clock::service::sync_handler;
    config.renew_servers_after_new_IP = false;
    config.ip_event_to_renew = IP_EVENT_STA_GOT_IP;
    config.index_of_first_server = 0;
    std::size_t count = 0;
    for (const std::string &server : _servers)
        if (!server.empty() && count < CONFIG_LWIP_SNTP_MAX_SERVERS)
            config.servers[count++] = server.c_str();
    config.num_of_servers = count;
    if (count == 0)
        return;
    const esp_err_t error = esp_netif_sntp_init(&config);
    if (error != ESP_OK)
    {
        MOKA_LOGW("The time servers won't be asked: %s.", esp_err_to_name(error));
        return;
    }
    _is_sntp_running = true;
    MOKA_LOGD("Asking %u time servers.", static_cast<unsigned>(count));
}

/**
 * @brief Останавливает клиент SNTP; @c _mutex уже взят.
 */
void moka::clock::service::stop_sntp()
{
    if (!_is_sntp_running)
        return;
    esp_netif_sntp_deinit();
    _is_sntp_running = false;
}

/**
 * @brief Задаёт сервер времени — обработчик изменения свойства
 *        @c ntp.server1 … @c ntp.server3.
 *
 * Клиент SNTP хранит указатели на имена серверов, поэтому он
 * останавливается, пока имя меняется, и запускается снова с новыми.
 *
 * @param index Номер сервера, от 0.
 * @param server Имя сервера; пусто — сервера нет.
 */
void moka::clock::service::set_server(std::size_t index, const std::string &server)
{
    const std::lock_guard<std::mutex> guard{_mutex};
    const bool was_running = _is_sntp_running;
    stop_sntp();
    _servers[index] = server;
    if (was_running)
        start_sntp();
}
