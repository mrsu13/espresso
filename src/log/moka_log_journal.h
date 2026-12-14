#pragma once

#include "moka_log_clock_event.h"
#include "moka_log_partition_storage.h"
#include "moka_log_printer.h"
#include "moka_log_ring.h"
#include "moka_log_site.h"
#include "moka_log_tags.h"
#include "moka_log_timeline.h"
#include "moka_log_value.h"
#include "moka_log_value_writer.h"
#include "moka_non_copyable.h"

#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>


namespace moka::log
{

/** @brief Очередь записей, которые ждут флеш-памяти, байты; лежит в PSRAM. */
constexpr std::size_t QUEUE_SIZE = 4096;

/** @brief Как часто задача журнала переносит записи во флеш-память, мс. */
constexpr std::uint32_t WRITE_PERIOD_MS = 1000;

/** @brief Стек задачи журнала, байты. */
constexpr std::uint32_t WRITER_STACK = 3072;

/** @brief Приоритет задачи журнала: ниже оболочки и ввода. */
constexpr UBaseType_t WRITER_PRIORITY = 1;

/** @brief Ядро задачи журнала: задачи Moka — на ядре 0. */
constexpr BaseType_t WRITER_CORE = 0;

class journal : moka::non_copyable
{

public:

    /** @brief Принимает строку журнала без перевода строки; @c false — вывод остановить. */
    using line_fn = moka::log::printer::line_fn;

    /** @brief Описатель записи о запуске. */
    static const moka::log::site BOOT_SITE;

    /** @brief Описатель записи о часах. */
    static const moka::log::site CLOCK_SITE;

    /** @brief Описатель записи о потерянных записях. */
    static const moka::log::site LOST_SITE;

    static moka::log::journal &instance();

    template<typename... Args>
    static void write(const moka::log::site &site, const Args &...args);

    void start();
    void use_properties();
    void set_wall(std::uint64_t wall, const char *source);
    [[nodiscard]] bool print(const line_fn &line, bool with_location);
    [[nodiscard]] bool clear();
    bool is_saved() const;
    bool was_cleared() const;
    void post(const moka::log::site &site, std::span<const moka::log::value> values);
    inline bool is_wanted(const moka::log::site &site) const;

    static std::uint32_t site_id(const moka::log::site &site);
    static const moka::log::site *resolve(std::uint32_t id);
    static void format_time(std::int64_t unix_us, std::string &text);

private:

    journal();

    static void writer_task(void *arg);
    static std::uint64_t uptime();
    static std::optional<std::uint64_t> wall_now();

    void post(const moka::log::site &site, std::span<const moka::log::value> values,
              std::optional<std::uint64_t> timestamp);
    void enqueue(const moka::log::site &site, std::span<const moka::log::value> values,
                 std::uint64_t timestamp, bool is_dated);
    void show(const moka::log::site &site, std::span<const moka::log::value> values,
              std::uint64_t timestamp, bool is_dated) const;
    void drain();
    bool push(std::span<const std::uint8_t> record);
    std::size_t pop(std::span<std::uint8_t, moka::log::MAX_RECORD_SIZE> record);
    bool is_selected(const char *tag) const;
    void set_debug_tags(const std::string &tags);

    /** @brief Место журнала: раздел @c log. */
    moka::log::partition_storage _storage;

    /** @brief Кольцо секторов в разделе; под @c _ring_lock. */
    moka::log::ring _ring;

    /** @brief Шкала времени журнала; под @c _lock. */
    moka::log::timeline _timeline;

    /** @brief Очередь записей — кольцевой буфер в PSRAM; под @c _lock. */
    std::unique_ptr<std::uint8_t, decltype(&heap_caps_free)> _queue;

    /** @brief Начало очереди, байты от начала буфера. */
    std::size_t _queue_head;

    /** @brief Сколько байтов в очереди. */
    std::size_t _queue_used;

    /** @brief Буфер, в котором собирается запись; под @c _lock. */
    std::array<std::uint8_t, moka::log::MAX_RECORD_SIZE> _scratch;

    /** @brief Номер последней записи. */
    std::uint32_t _seq;

    /** @brief Сколько записей не легло в полную очередь. */
    std::uint32_t _lost;

    /** @brief Отладочные сообщения включены (свойство @c log.debug.enabled). */
    std::atomic<bool> _debug_enabled;

    /** @brief Метки отладки (свойство @c log.debug.tags); под @c _lock. */
    moka::log::tags _debug_tags;

    /** @brief Раздел журнала открыт: записи идут во флеш-память. */
    bool _is_saving;

    /** @brief start() уже был. */
    bool _is_started;

    /** @brief Задача журнала. */
    TaskHandle_t _writer;

    /** @brief Замок очереди, шкалы, номеров и отбора сообщений. */
    mutable std::mutex _lock;

    /** @brief Замок кольца: его берут задача журнала, вывод и очистка. */
    std::mutex _ring_lock;
};

}


// Реализация

// Открытые

/**
 * @brief Пишет сообщение вызова в журнал — для макросов @c MOKA_LOGE …
 *        @c MOKA_LOGD (moka_log.h).
 *
 * Аргументы становятся значениями записи (moka::log::value_writer);
 * отладочное сообщение при выключенной отладке отбрасывается сразу, не
 * разбирая аргументов.
 *
 * @tparam Args Типы аргументов строки формата.
 * @param site Описатель вызова.
 * @param args Аргументы строки формата.
 */
template<typename... Args>
void moka::log::journal::write(const moka::log::site &site, const Args &...args)
{
    moka::log::journal &journal = instance();
    if (!journal.is_wanted(site))
        return;
    moka::log::value_writer writer;
    (writer.add(args), ...);
    journal.post(site, writer.values());
}

/**
 * @brief Говорит, может ли сообщение куда-нибудь попасть: отладочное — только
 *        при включённой отладке.
 * @param site Описатель вызова.
 * @return @c false, если сообщение можно отбросить сразу.
 */
bool moka::log::journal::is_wanted(const moka::log::site &site) const
{
    return site.severity != moka::log::severity::debug
           || _debug_enabled.load(std::memory_order_relaxed);
}
