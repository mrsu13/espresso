/**
 * @file moka_log_journal.h
 * @brief Объявление журнала Moka moka::log::journal.
 */

/**
 * @file moka_log_journal.cpp
 * @brief Журнал Moka: отбор сообщений, вывод в терминал и записи во
 *        флеш-памяти.
 */

#include "moka_log_journal.h"

#include "moka_clock_local_time.h"
#include "moka_log.h"
#include "moka_log_p.h"
#include "moka_log_properties.h"
#include "moka_log_record.h"
#include "moka_log_render_message.h"

#include <esp_app_desc.h>
#include <esp_log.h>
#include <esp_memory_utils.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <sdkconfig.h>
#include <sys/time.h>

#include <cstdio>
#include <utility>


namespace
{

/** @brief Метка журнала файла: её берут макросы MOKA_LOGE … MOKA_LOGD (moka_log.h). */
constexpr const char *MOKA_LOG_TAG = "log";

}


namespace moka::log::p
{

/** @brief Микросекунд в секунде. */
constexpr std::int64_t US_PER_SECOND = 1000000;

/**
 * @brief Возвращает причину перезапуска словами — для записи о запуске.
 * @param reason Причина (esp_reset_reason()).
 * @return Причина по-английски, как сообщения журнала.
 */
const char *reset_reason_text(esp_reset_reason_t reason)
{
    switch (reason)
    {
    case ESP_RST_POWERON:
        return "power-on";
    case ESP_RST_EXT:
        return "external pin";
    case ESP_RST_SW:
        return "software restart";
    case ESP_RST_PANIC:
        return "panic";
    case ESP_RST_INT_WDT:
        return "interrupt watchdog";
    case ESP_RST_TASK_WDT:
        return "task watchdog";
    case ESP_RST_WDT:
        return "other watchdog";
    case ESP_RST_DEEPSLEEP:
        return "deep sleep";
    case ESP_RST_BROWNOUT:
        return "brownout";
    default:
        return "other";
    }
}

/**
 * @brief Возвращает цвет строки уровня — как у журнала ESP-IDF, если цвета
 *        включены (@c CONFIG_LOG_COLORS).
 * @param severity Уровень.
 * @return Последовательность @c SGR; пусто — цвета нет.
 */
const char *severity_color(moka::log::severity severity)
{
#if CONFIG_LOG_COLORS
    switch (severity)
    {
    case moka::log::severity::error:
        return "\033[0;31m";
    case moka::log::severity::warning:
        return "\033[0;33m";
    case moka::log::severity::info:
        return "\033[0;32m";
    case moka::log::severity::debug:
        break;
    }
#endif
    static_cast<void>(severity);
    return "";
}

}


/**
 * @class moka::log::journal
 * @brief Журнал Moka (раздел 7.11 документа об устройстве).
 *
 * Каждый вызов @c MOKA_LOGE … @c MOKA_LOGD идёт сюда (write()), и одна
 * проверка решает, куда сообщение попадёт. Метка выбрана, если свойство
 * @c log.debug.enabled включено и метка есть в @c log.debug.tags или
 * список пуст:
 *
 * | Сообщение | Журнал во флеш-памяти | Экран и последовательный порт |
 * |---|---|---|
 * | ошибка, предупреждение | всегда | всегда |
 * | сведения | всегда | только у выбранных меток |
 * | отладка | только у выбранных меток | только у выбранных меток |
 *
 * На экран сообщение выводит сам журнал — строкой со временем суток,
 * буквой уровня, меткой и текстом, в цвете уровня — через вывод журнала
 * ESP-IDF (@c esp_log_write()): до запуска терминала он идёт в UART0, а
 * потом — через терминал, на монитор и в UART0 (раздел 6.4). Сообщения
 * самого ESP-IDF идут прежним путём и во флеш-память не попадают.
 *
 * Запись во флеш-память. Вызов только собирает запись
 * (moka::log::record) и ставит её в очередь — кольцевой буфер в PSRAM, —
 * а во флеш-память записи переносит задача журнала, раз в
 * @c WRITE_PERIOD_MS или когда очередь заполнилась наполовину: запись во
 * флеш-память выключает её кэш на обоих ядрах, а стирание сектора — это
 * десятки миллисекунд. Если очередь полна, запись отбрасывается, а
 * журнал потом отмечает, сколько записей пропало. Записи, которые ещё в
 * очереди, при сбое пропадают.
 *
 * Запись хранит не текст, а номер описателя вызова (moka::log::site) —
 * его адрес во флеш-памяти. Журнал всегда принадлежит работающей сборке:
 * журнал другой сборки стирается при запуске (moka::log::ring::open()),
 * поэтому адрес годится. Время записей — шкала moka::log::timeline;
 * когда часы ставят (set_wall()), журнал делает запись о часах.
 *
 * Журнал — один на программу (instance()): к нему обращаются макросы из
 * любой задачи. До start() сообщения только выводятся.
 */

/** @brief Описатель записи о запуске: версия, сборка и причина перезапуска. */
const moka::log::site moka::log::journal::BOOT_SITE{"Boot: Moka %s, build %s; reset: %s.", "log",
                                                     __FILE__, __LINE__,
                                                     moka::log::severity::info};

/** @brief Описатель записи о часах: откуда время и настоящее время. */
const moka::log::site moka::log::journal::CLOCK_SITE{"Clock set by %s.", "log", __FILE__,
                                                      __LINE__, moka::log::severity::info};

/** @brief Описатель записи о потерянных записях. */
const moka::log::site moka::log::journal::LOST_SITE{
    "%u log records were lost: the queue was full.", "log", __FILE__, __LINE__,
    moka::log::severity::warning};


// Открытые

/**
 * @brief Возвращает журнал программы; создаёт его при первом вызове.
 * @return Журнал.
 */
moka::log::journal &moka::log::journal::instance()
{
    static moka::log::journal journal;
    return journal;
}

/**
 * @brief Запускает запись во флеш-память.
 *
 * Открывает журнал в разделе @c log (журнал другой сборки стирается),
 * начинает шкалу времени с последней записи, запускает задачу журнала и
 * делает запись о запуске. Раздела нет — журнал не сохраняется, и об
 * этом предупреждение. Повторный вызов ничего не делает.
 */
void moka::log::journal::start()
{
    if (_is_started)
        return;
    const esp_app_desc_t *const app = esp_app_get_description();
    const std::uint32_t build = moka::log::p::load_le<std::uint32_t>(app->app_elf_sha256);
    bool is_open = false;
    {
        const std::lock_guard<std::mutex> guard{_ring_lock};
        is_open = _storage.is_found() && _ring.open(build);
    }
    std::unique_ptr<std::uint8_t, decltype(&heap_caps_free)> queue{
        static_cast<std::uint8_t *>(heap_caps_malloc(moka::log::QUEUE_SIZE, MALLOC_CAP_SPIRAM)),
        &heap_caps_free};
    {
        const std::lock_guard<std::mutex> guard{_lock};
        _timeline.start(_ring.last_timestamp(), wall_now(), uptime());
        _seq = _ring.last_seq();
        _queue = std::move(queue);
        _is_saving = is_open && _queue;
        _is_started = true;
    }
    if (_is_saving
        && xTaskCreatePinnedToCore(&moka::log::journal::writer_task, "log",
                                   moka::log::WRITER_STACK, this, moka::log::WRITER_PRIORITY,
                                   &_writer, moka::log::WRITER_CORE)
               != pdPASS)
    {
        const std::lock_guard<std::mutex> guard{_lock};
        _is_saving = false;
        _writer = nullptr;
    }

    std::array<char, 9> build_text{};
    std::snprintf(build_text.data(), build_text.size(), "%02x%02x%02x%02x",
                  app->app_elf_sha256[0], app->app_elf_sha256[1], app->app_elf_sha256[2],
                  app->app_elf_sha256[3]);
    write(BOOT_SITE, app->version, build_text.data(),
          moka::log::p::reset_reason_text(esp_reset_reason()));
    if (!_storage.is_found())
        MOKA_LOGW("No log partition: the log is not saved. Flash Moka over USB once.");
    else if (!_is_saving)
        MOKA_LOGW("The log partition doesn't work: the log is not saved.");
}

/**
 * @brief Берёт значения свойств журнала и следит за ними.
 *
 * Свойства читаются при запуске после журнала, поэтому их значения
 * журнал берёт отдельно, когда они прочитаны, а новые ему передают
 * обработчики изменения.
 */
void moka::log::journal::use_properties()
{
    moka::log::properties::debug_enabled.set_change_handler(
        [this](const bool &is_enabled) { _debug_enabled = is_enabled; });
    moka::log::properties::debug_tags.set_change_handler(
        [this](const std::string &tags) { set_debug_tags(tags); });
    _debug_enabled = moka::log::properties::debug_enabled.value();
    set_debug_tags(moka::log::properties::debug_tags.value());
}

/**
 * @brief Говорит журналу, что часы поставили.
 *
 * О первой постановке часов после запуска и о сдвиге больше секунды
 * журнал делает запись о часах: со временем журнала до постановки — по
 * нему moka::log::printer найдёт настоящее время записей, сделанных
 * раньше.
 *
 * @param wall Настоящее время, микросекунды от 2026-01-01 00:00 UTC.
 * @param source Откуда время: @c SNTP или @c clock! — слово оболочки.
 */
void moka::log::journal::set_wall(std::uint64_t wall, const char *source)
{
    std::optional<moka::log::clock_event> event;
    {
        const std::lock_guard<std::mutex> guard{_lock};
        event = _timeline.set_wall(wall, uptime());
    }
    if (!event)
        return;
    moka::log::value_writer writer;
    writer.add(source);
    writer.add(event->wall_time);
    post(CLOCK_SITE, writer.values(), event->log_time);
}

/**
 * @brief Выводит журнал строками — для @c .log и @c log-save.
 *
 * Сначала во флеш-память уходят записи из очереди, чтобы вывод их
 * показал; пока журнал выводится, задача журнала ждёт.
 *
 * @param line Получатель строк.
 * @param with_location Дописывать к строке файл и строку вызова.
 * @return @c true, если вывел весь журнал; @c false — журнала нет или
 *         получатель остановил вывод.
 */
bool moka::log::journal::print(const line_fn &line, bool with_location)
{
    const std::lock_guard<std::mutex> guard{_ring_lock};
    if (!_ring.is_open())
        return false;
    drain();
    const moka::log::printer printer{_ring, &moka::log::journal::resolve, BOOT_SITE, CLOCK_SITE,
                                     &moka::log::journal::format_time};
    return printer.print(line, with_location);
}

/**
 * @brief Стирает журнал — для @c log-clear; записи из очереди тоже
 *        пропадают.
 * @return @c true, если стёр.
 */
bool moka::log::journal::clear()
{
    const std::lock_guard<std::mutex> guard{_ring_lock};
    {
        const std::lock_guard<std::mutex> queue_guard{_lock};
        _queue_head = 0;
        _queue_used = 0;
    }
    return _ring.is_open() && _ring.clear();
}

/**
 * @brief Говорит, сохраняется ли журнал.
 * @return @c true, если раздел журнала открыт и задача журнала работает.
 */
bool moka::log::journal::is_saved() const
{
    const std::lock_guard<std::mutex> guard{_lock};
    return _is_saving;
}

/**
 * @brief Говорит, стёр ли start() журнал другой сборки прошивки: после
 *        обновления, отката или прошивки по USB.
 * @return @c true, если стёр.
 */
bool moka::log::journal::was_cleared() const
{
    return _ring.was_cleared();
}

/**
 * @brief Принимает сообщение вызова: выводит его и ставит запись в очередь,
 *        если они нужны.
 * @param site Описатель вызова.
 * @param values Значения — аргументы строки формата.
 */
void moka::log::journal::post(const moka::log::site &site,
                              std::span<const moka::log::value> values)
{
    post(site, values, std::nullopt);
}

/**
 * @brief Возвращает номер описателя вызова для записи — его адрес.
 * @param site Описатель.
 * @return Номер.
 */
std::uint32_t moka::log::journal::site_id(const moka::log::site &site)
{
    return static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(&site));
}

/**
 * @brief Находит описатель вызова по номеру из записи.
 * @param id Номер — адрес описателя.
 * @return Описатель; @c nullptr — адрес не во флеш-памяти констант или не
 *         выровнен: запись испорчена.
 */
const moka::log::site *moka::log::journal::resolve(std::uint32_t id)
{
    const std::uintptr_t address = id;
    if (address % alignof(moka::log::site) != 0)
        return nullptr;
    const moka::log::site *const site = reinterpret_cast<const moka::log::site *>(address);
    return esp_ptr_in_drom(site) ? site : nullptr;
}

/**
 * @brief Дописывает к тексту местные дату и время — для вывода журнала.
 * @param unix_us Время Unix, микросекунды.
 * @param text Текст.
 */
void moka::log::journal::format_time(std::int64_t unix_us, std::string &text)
{
    moka::clock::local_time::format(unix_us, true, text);
}


// Закрытые

/**
 * @brief Создаёт журнал: находит раздел, но не открывает его (start()).
 */
moka::log::journal::journal()
    : _storage{}
    , _ring{_storage}
    , _timeline{}
    , _queue{nullptr, &heap_caps_free}
    , _queue_head{0}
    , _queue_used{0}
    , _scratch{}
    , _seq{0}
    , _lost{0}
    , _debug_enabled{false}
    , _debug_tags{}
    , _is_saving{false}
    , _is_started{false}
    , _writer{nullptr}
{
}

/**
 * @brief Задача журнала: раз в @c WRITE_PERIOD_MS или по уведомлению
 *        переносит записи из очереди во флеш-память.
 * @param arg Журнал.
 */
void moka::log::journal::writer_task(void *arg)
{
    moka::log::journal &journal = *static_cast<moka::log::journal *>(arg);
    for (;;)
    {
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(moka::log::WRITE_PERIOD_MS));
        const std::lock_guard<std::mutex> guard{journal._ring_lock};
        journal.drain();
    }
}

/**
 * @brief Возвращает время от запуска платы.
 * @return Микросекунды.
 */
std::uint64_t moka::log::journal::uptime()
{
    return static_cast<std::uint64_t>(esp_timer_get_time());
}

/**
 * @brief Возвращает настоящее время, если плата его знает.
 * @return Микросекунды от 2026-01-01 00:00 UTC; пусто — часы показывают
 *         время раньше 2026 года: их не ставили.
 */
std::optional<std::uint64_t> moka::log::journal::wall_now()
{
    timeval now{};
    gettimeofday(&now, nullptr);
    if (now.tv_sec < moka::log::EPOCH_UNIX_SECONDS)
        return std::nullopt;
    return static_cast<std::uint64_t>(
        (static_cast<std::int64_t>(now.tv_sec) - moka::log::EPOCH_UNIX_SECONDS)
            * moka::log::p::US_PER_SECOND
        + now.tv_usec);
}

/**
 * @brief Принимает сообщение: одна проверка решает, выводить ли его и
 *        ставить ли запись в очередь.
 * @param site Описатель вызова.
 * @param values Значения.
 * @param timestamp Время записи; пусто — сейчас. Своё время — у записи о
 *        часах.
 */
void moka::log::journal::post(const moka::log::site &site,
                              std::span<const moka::log::value> values,
                              std::optional<std::uint64_t> timestamp)
{
    bool to_screen = false;
    std::uint64_t time = 0;
    bool is_dated = false;
    {
        const std::lock_guard<std::mutex> guard{_lock};
        const bool is_chosen = is_selected(site.tag);
        to_screen = is_chosen
                    || static_cast<std::uint8_t>(site.severity)
                           >= static_cast<std::uint8_t>(moka::log::severity::warning);
        const bool to_log =
            _is_saving && (is_chosen || site.severity != moka::log::severity::debug);
        if (!to_screen && !to_log)
            return;
        is_dated = !timestamp && _timeline.is_dated();
        time = timestamp ? *timestamp : _timeline.now(uptime());
        if (to_log)
            enqueue(site, values, time, is_dated);
    }
    if (to_screen)
        show(site, values, time, is_dated);
}

/**
 * @brief Собирает запись и ставит её в очередь; @c _lock уже взят.
 *
 * Если очередь заполнилась наполовину, задача журнала просыпается
 * раньше срока.
 *
 * @param site Описатель вызова.
 * @param values Значения.
 * @param timestamp Время записи.
 * @param is_dated Время — настоящее.
 */
void moka::log::journal::enqueue(const moka::log::site &site,
                                 std::span<const moka::log::value> values,
                                 std::uint64_t timestamp, bool is_dated)
{
    moka::log::record record;
    record.header.seq = ++_seq;
    record.header.timestamp = timestamp;
    record.header.severity = site.severity;
    record.header.is_dated = is_dated;
    record.header.site = site_id(site);
    record.values = values;
    const std::size_t size = record.encode(_scratch);
    if (size == 0 || !push(std::span<const std::uint8_t>{_scratch}.first(size)))
    {
        ++_lost;
        return;
    }
    if (_writer && _queue_used > moka::log::QUEUE_SIZE / 2)
        xTaskNotifyGive(_writer);
}

/**
 * @brief Выводит сообщение строкой через вывод журнала ESP-IDF: время
 *        суток (или время от запуска, пока время не известно), буква
 *        уровня, метка и текст, в цвете уровня.
 * @param site Описатель вызова.
 * @param values Значения.
 * @param timestamp Время записи.
 * @param is_dated Время — настоящее.
 */
void moka::log::journal::show(const moka::log::site &site,
                              std::span<const moka::log::value> values, std::uint64_t timestamp,
                              bool is_dated) const
{
    std::string text{moka::log::p::severity_color(site.severity)};
    if (is_dated)
        moka::clock::local_time::format(moka::log::EPOCH_UNIX_SECONDS * moka::log::p::US_PER_SECOND
                                            + static_cast<std::int64_t>(timestamp),
                                        false, text);
    else
        moka::log::p::append_elapsed(uptime(), text);
    text += ' ';
    text += moka::log::p::severity_letter(site.severity);
    text += ' ';
    text += site.tag;
    text += ": ";
    moka::log::render_message(site.format, values, text);
    if (*moka::log::p::severity_color(site.severity))
        text += "\033[0m";
    esp_log_write(ESP_LOG_ERROR, site.tag, "%s\n", text.c_str());
}

/**
 * @brief Переносит записи из очереди во флеш-память; @c _ring_lock уже
 *        взят.
 *
 * Запись переписывается из очереди во внутреннюю ОЗУ: пока флеш-память
 * пишется, кэш выключен, и PSRAM недоступна. Если записи пропадали,
 * журнал отмечает, сколько, — эта запись ляжет в следующий раз.
 */
void moka::log::journal::drain()
{
    std::array<std::uint8_t, moka::log::MAX_RECORD_SIZE> record{};
    std::uint32_t lost = 0;
    for (;;)
    {
        std::size_t size = 0;
        {
            const std::lock_guard<std::mutex> guard{_lock};
            size = pop(record);
            if (size == 0)
                lost = std::exchange(_lost, 0);
        }
        if (size == 0)
            break;
        if (!_ring.append(std::span<const std::uint8_t>{record}.first(size)))
            ESP_LOGW(MOKA_LOG_TAG, "A log record couldn't be written to flash.");
    }
    if (lost > 0)
        write(LOST_SITE, static_cast<unsigned>(lost));
}

/**
 * @brief Кладёт запись в конец очереди; @c _lock уже взят.
 * @param record Запись в байтах.
 * @return @c false — очереди нет или места не хватает.
 */
bool moka::log::journal::push(std::span<const std::uint8_t> record)
{
    if (!_queue || _queue_used + record.size() > moka::log::QUEUE_SIZE)
        return false;
    std::uint8_t *const queue = _queue.get();
    std::size_t tail = (_queue_head + _queue_used) % moka::log::QUEUE_SIZE;
    for (const std::uint8_t byte : record)
    {
        queue[tail] = byte;
        tail = (tail + 1) % moka::log::QUEUE_SIZE;
    }
    _queue_used += record.size();
    return true;
}

/**
 * @brief Достаёт запись из начала очереди; @c _lock уже взят.
 * @param record Куда.
 * @return Длина записи, байты; 0 — очередь пуста.
 */
std::size_t moka::log::journal::pop(std::span<std::uint8_t, moka::log::MAX_RECORD_SIZE> record)
{
    if (!_queue || _queue_used < 2)
        return 0;
    const std::uint8_t *const queue = _queue.get();
    const std::size_t size = queue[_queue_head]
                             | (queue[(_queue_head + 1) % moka::log::QUEUE_SIZE] << 8);
    if (size < 2 || size > record.size() || size > _queue_used)
    {
        // Так не бывает: в очередь кладутся только целые записи.
        _queue_head = 0;
        _queue_used = 0;
        return 0;
    }
    for (std::size_t i = 0; i < size; ++i)
        record[i] = queue[(_queue_head + i) % moka::log::QUEUE_SIZE];
    _queue_head = (_queue_head + size) % moka::log::QUEUE_SIZE;
    _queue_used -= size;
    return size;
}

/**
 * @brief Говорит, выбрана ли метка; @c _lock уже взят.
 * @param tag Метка модуля.
 * @return @c true, если отладка включена и метка в списке или список пуст.
 */
bool moka::log::journal::is_selected(const char *tag) const
{
    return _debug_enabled.load(std::memory_order_relaxed) && _debug_tags.contains(tag);
}

/**
 * @brief Задаёт метки отладки.
 * @param tags Метки через пробел.
 */
void moka::log::journal::set_debug_tags(const std::string &tags)
{
    moka::log::tags parsed{tags};
    const std::lock_guard<std::mutex> guard{_lock};
    _debug_tags = std::move(parsed);
}
