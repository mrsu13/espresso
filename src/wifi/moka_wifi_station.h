#pragma once

#include "moka_external_allocator.h"
#include "moka_non_copyable.h"
#include "moka_wifi_station_status.h"

#include <esp_err.h>
#include <esp_event.h>
#include <esp_netif.h>
#include <esp_timer.h>
#include <esp_wifi_types.h>

#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string_view>


namespace moka::wifi
{

class station : moka::non_copyable
{

public:

    /** @brief Сколько сетей самое большее отдаёт поиск (scan_results()). */
    static constexpr std::size_t MAX_NETWORKS = 32;

    /** @brief Сколько раз подряд плата пробует подключиться, пока не сдастся. */
    static constexpr int MAX_ATTEMPTS = 5;

    /** @brief Сколько секунд плата пробует подключиться, пока не сдастся. */
    static constexpr int CONNECT_TIMEOUT_S = 30;

    station();
    ~station();

    esp_err_t connect(std::string_view network, std::string_view password);
    void disconnect();
    esp_err_t start_scan();
    bool is_scan_done();
    esp_err_t scan_results(moka::external_vector<wifi_ap_record_t> &records);
    void finish_scan();
    moka::wifi::station_status status();
    bool take_change();
    int signal();

    static void quiet_log();

private:

    static void event_handler(void *arg, esp_event_base_t base, std::int32_t id, void *data);
    static void timeout_handler(void *arg);

    esp_err_t prepare();
    esp_err_t start();
    void stop();
    void fail(std::string_view network, esp_err_t error);
    void on_disconnected(const wifi_event_sta_disconnected_t &event);
    void on_got_ip(const ip_event_got_ip_t &event);
    void on_timeout();
    void restart_timer();

    /**
     * @brief Замок полей, которые меняют и обработчики событий ESP-IDF, и
     *        задача, которая вызывает методы, — @c _is_wanted и дальше.
     */
    std::mutex _mutex;

    /** @brief Сетевой интерфейс станции; @c nullptr, пока драйвер не запущен. */
    esp_netif_t *_netif;

    /** @brief Таймер, по которому плата перестаёт пробовать подключиться. */
    esp_timer_handle_t _timer;

    /** @brief Обработчик событий Wi-Fi в цикле событий ESP-IDF. */
    esp_event_handler_instance_t _wifi_handler;

    /** @brief Обработчик события «получен адрес» в цикле событий ESP-IDF. */
    esp_event_handler_instance_t _ip_handler;

    /** @brief Готовы ли сеть, цикл событий, обработчики и таймер (prepare()). */
    bool _is_prepared;

    /** @brief Запущен ли драйвер Wi-Fi — включено ли радио. */
    bool _is_started;

    /** @brief Нужна ли связь: тогда, если она обрывается, плата подключается снова. */
    bool _is_wanted;

    /**
     * @brief Кончается ли прежний сеанс драйвера: до его события «станция
     *        запущена» обрывы связи — от прежнего сеанса.
     */
    bool _is_leaving;

    /** @brief Закончил ли драйвер поиск сетей. */
    bool _is_scan_done;

    /** @brief Изменилось ли состояние так, что о нём стоит сказать (take_change()). */
    bool _is_changed;

    /** @brief Какая по счёту попытка подключиться идёт. */
    int _attempts;

    /** @brief Состояние станции. */
    moka::wifi::station_status _status;
};

}
