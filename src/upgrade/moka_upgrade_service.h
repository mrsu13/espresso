#pragma once

#include "moka_non_copyable.h"
#include "moka_upgrade_board_versions.h"
#include "moka_upgrade_event.h"
#include "moka_wifi_station.h"

#include <esp_timer.h>

#include <atomic>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>


namespace moka::upgrade
{

class service : moka::non_copyable
{

public:

    explicit service(moka::wifi::station &wifi);
    ~service();

    void start();

    std::optional<moka::upgrade::event> take_event();
    [[nodiscard]] bool try_lock();
    void unlock();
    void note_check();
    inline bool is_working() const;
    inline int progress() const;

    static moka::upgrade::board_versions board();

private:

    static void tick_callback(void *arg);
    static void work_task(void *arg);
    void on_tick();
    void work();
    void announce(const std::string &version);
    void post(const moka::upgrade::event &event);

    /** @brief Станция Wi-Fi: проверки идут, только пока она подключена. */
    moka::wifi::station &_wifi;

    /** @brief Таймер ESP-IDF, который будит проверку (on_tick()); @c nullptr до start(). */
    esp_timer_handle_t _timer;

    /** @brief Защищает настройки, времена проверок и событие. */
    std::mutex _mutex;

    /**
     * @brief Свободный слот прошивки: пишет в него одно обновление за раз —
     *        фоновое или из оболочки (try_lock()).
     */
    std::mutex _slot_mutex;

    /** @brief Копия свойства @c upgrade.url. */
    std::string _url;

    /** @brief Копия свойства @c upgrade.check.interval, часы. */
    int _check_interval;

    /** @brief Копия свойства @c upgrade.auto.enabled. */
    bool _is_auto;

    /** @brief Когда Wi-Fi подключился, мкс от запуска; 0 — не подключён. */
    std::int64_t _connected_us;

    /** @brief Когда проверка последний раз дошла до сервера, мкс; 0 — ни разу. */
    std::int64_t _last_check_us;

    /** @brief Когда последний раз начиналась проверка по расписанию, мкс; 0 — ни разу. */
    std::int64_t _last_attempt_us;

    /** @brief Событие, о котором оболочка ещё не сообщила. */
    std::optional<moka::upgrade::event> _event;

    /** @brief Версия, о которой уже сообщено, что она доступна; задача проверки. */
    std::string _announced;

    /** @brief @c true, пока идёт фоновая проверка. */
    std::atomic<bool> _is_working;

    /** @brief Сколько процентов образа записала фоновая проверка; -1 — не пишет. */
    std::atomic<int> _progress;
};

}


// Реализация

// Открытые

/**
 * @brief Сообщает, идёт ли фоновая проверка.
 * @return @c true, если задача проверки работает.
 */
bool moka::upgrade::service::is_working() const
{
    return _is_working.load();
}

/**
 * @brief Возвращает, сколько процентов образа записала фоновая проверка.
 * @return Проценты; -1, если она образ не пишет или его размер не известен.
 */
int moka::upgrade::service::progress() const
{
    return _progress.load();
}
