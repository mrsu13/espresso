/**
 * @file moka_upgrade_service.h
 * @brief Объявление фоновой проверки обновлений moka::upgrade::service.
 */

/**
 * @file moka_upgrade_service.cpp
 * @brief Фоновая проверка обновлений: по расписанию, пока Wi-Fi подключён.
 */

#include "moka_upgrade_service.h"

#include "moka_firmware_installer.h"
#include "moka_firmware_slot.h"
#include "moka_log.h"
#include "moka_net_http_download.h"
#include "moka_upgrade_properties.h"

#include <esp_app_desc.h>
#include <esp_ota_ops.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <algorithm>
#include <cstring>
#include <span>


namespace
{

/** @brief Метка журнала файла: её берут макросы MOKA_LOGE … MOKA_LOGD (moka_log.h). */
constexpr const char *MOKA_LOG_TAG = "upgrade";

}


namespace moka::upgrade::p
{

/** @brief Как часто таймер будит проверку, мкс: 30 с. */
constexpr std::int64_t TICK_US = 30LL * 1000 * 1000;

/** @brief Через сколько после подключения Wi-Fi — первая проверка, мкс: минута. */
constexpr std::int64_t FIRST_CHECK_DELAY_US = 60LL * 1000 * 1000;

/** @brief Через сколько повторить проверку, которая не дошла до сервера, мкс: 10 мин. */
constexpr std::int64_t RETRY_DELAY_US = 10LL * 60 * 1000 * 1000;

/** @brief Микросекунд в часе. */
constexpr std::int64_t US_PER_HOUR = 3600LL * 1000 * 1000;

/**
 * @brief Стек задачи проверки, байты: клиент HTTP, запись и проверка образа
 *        ESP-IDF; во внутренней ОЗУ, только пока проверка идёт.
 */
constexpr std::uint32_t WORK_STACK = 8192;

/** @brief Приоритет задачи проверки: ниже оболочки и ввода — она ждёт их. */
constexpr UBaseType_t WORK_PRIORITY = 1;

/** @brief Ядро задачи проверки — ядро Wi-Fi и сети; видеовывод — на другом. */
constexpr BaseType_t WORK_CORE = 0;

/**
 * @brief Возвращает текстовое поле описания приложения строкой.
 * @param field Поле: версия или имя проекта; может быть без нулевого байта.
 * @return Текст поля.
 */
template<std::size_t SIZE>
std::string field_text(const char (&field)[SIZE])
{
    return std::string{field, ::strnlen(field, SIZE)};
}

/**
 * @brief Сообщает, работает ли прошивка «на пробу» — ещё не подтвердила себя.
 * @return @c true, если её состояние — @c ESP_OTA_IMG_PENDING_VERIFY.
 */
bool is_running_on_trial()
{
    esp_ota_img_states_t state = ESP_OTA_IMG_UNDEFINED;
    return esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) == ESP_OK
        && state == ESP_OTA_IMG_PENDING_VERIFY;
}

}


/**
 * @class moka::upgrade::service
 * @brief Фоновая проверка обновлений прошивки (раздел 7.9 документа об
 *        устройстве).
 *
 * Пока Wi-Fi подключён и свойство @c upgrade.url не пустое, служба
 * проверяет, нет ли по этому адресу прошивки новее работающей: примерно
 * через минуту после подключения, а затем раз в @c upgrade.check.interval
 * часов; проверку, которая не дошла до сервера, она повторяет через
 * 10 минут. Таймер ESP-IDF будит её каждые 30 с (on_tick()), а саму
 * проверку ведёт задача, которая создаётся на время проверки (work()): её
 * стек во внутренней ОЗУ занят только тогда.
 *
 * Проверка читает начало образа и решает по нему
 * (moka::upgrade::board_versions::judge()), ставить ли прошивку. Новую
 * прошивку она, если включено @c upgrade.auto.enabled, пишет в свободный
 * слот и проверяет вместе с подписью (moka::firmware::installer) — в том же
 * ответе сервера, так что ставится ровно то, что проверено; иначе только
 * сообщает, что прошивка есть. Плату она не перезапускает: перезапуск
 * потерял бы слова, не сохранённые @c save, и текст редактора; новая
 * прошивка запустится при следующем перезапуске. Что вышло, оболочка
 * узнаёт событием (take_event()) и сообщает перед приглашением.
 *
 * В свободный слот пишет одно обновление за раз: фоновое и слова оболочки
 * @c firmware-update и @c upgrade-check берут его через try_lock(). Пока
 * прошивка работает «на пробу», проверки нет: ESP-IDF не даёт обновлять
 * неподтверждённую прошивку.
 */


// Открытые

/**
 * @brief Создаёт службу; проверки начинает start().
 * @param wifi Станция Wi-Fi; должна жить дольше службы.
 */
moka::upgrade::service::service(moka::wifi::station &wifi)
    : _wifi{wifi}
    , _timer{nullptr}
    , _mutex{}
    , _slot_mutex{}
    , _url{}
    , _check_interval{0}
    , _is_auto{false}
    , _connected_us{0}
    , _last_check_us{0}
    , _last_attempt_us{0}
    , _event{}
    , _announced{}
    , _is_working{false}
    , _progress{-1}
{
}

/**
 * @brief Останавливает таймер проверок.
 *
 * На практике не вызывается: приложение работает, пока плата включена.
 */
moka::upgrade::service::~service()
{
    if (!_timer)
        return;
    esp_timer_stop(_timer);
    esp_timer_delete(_timer);
}

/**
 * @brief Берёт значения свойств обновления и запускает таймер проверок.
 *
 * Вызывается один раз, когда свойства прочитаны из NVS, — до запуска
 * оболочки: дальше новые значения службе передают обработчики изменения
 * свойств, а их вызывает задача оболочки.
 */
void moka::upgrade::service::start()
{
    {
        const std::lock_guard lock{_mutex};
        _url = moka::upgrade::properties::url.value();
        _check_interval = moka::upgrade::properties::check_interval.value();
        _is_auto = moka::upgrade::properties::auto_enabled.value();
    }
    moka::upgrade::properties::url.set_change_handler(
        [this](const std::string &url)
        {
            const std::lock_guard lock{_mutex};
            _url = url;
        });
    moka::upgrade::properties::check_interval.set_change_handler(
        [this](const int &hours)
        {
            const std::lock_guard lock{_mutex};
            _check_interval = hours;
        });
    moka::upgrade::properties::auto_enabled.set_change_handler(
        [this](const bool &is_auto)
        {
            const std::lock_guard lock{_mutex};
            _is_auto = is_auto;
        });

    esp_timer_create_args_t args{};
    args.callback = &moka::upgrade::service::tick_callback;
    args.arg = this;
    args.dispatch_method = ESP_TIMER_TASK;
    args.name = "upgrade";
    args.skip_unhandled_events = true;
    if (esp_timer_create(&args, &_timer) != ESP_OK
        || esp_timer_start_periodic(_timer, moka::upgrade::p::TICK_US) != ESP_OK)
        MOKA_LOGW("Upgrade checks not started.");
}

/**
 * @brief Отдаёт событие, о котором оболочка ещё не сообщила.
 *
 * Оболочка зовёт это перед приглашением: так сообщение не сбивает
 * набираемую строку. Событие отдаётся один раз; из двух событий подряд
 * остаётся последнее.
 *
 * @return Событие; пусто, если сообщать не о чем.
 */
std::optional<moka::upgrade::event> moka::upgrade::service::take_event()
{
    const std::lock_guard lock{_mutex};
    std::optional<moka::upgrade::event> event = std::move(_event);
    _event.reset();
    return event;
}

/**
 * @brief Занимает свободный слот прошивки для обновления из оболочки.
 *
 * Отпускает слот unlock() — в той же задаче.
 *
 * @return @c true, если слот свободен и теперь занят; @c false, если в него
 *         пишет фоновая проверка.
 */
bool moka::upgrade::service::try_lock()
{
    return _slot_mutex.try_lock();
}

/**
 * @brief Отпускает свободный слот, занятый try_lock().
 */
void moka::upgrade::service::unlock()
{
    _slot_mutex.unlock();
}

/**
 * @brief Отмечает проверку из оболочки: следующая по расписанию — через
 *        @c upgrade.check.interval часов от неё.
 */
void moka::upgrade::service::note_check()
{
    const std::int64_t now = esp_timer_get_time();
    const std::lock_guard lock{_mutex};
    _last_check_us = now;
    _last_attempt_us = now;
}

/**
 * @brief Читает версии прошивки на плате: работающей, записанной и той, что
 *        не запустилась.
 *
 * Образ в слоте, из которого прошивка не работает, проверяется целиком
 * (moka::firmware::slot::all()) — доли секунды.
 *
 * @return Версии.
 */
moka::upgrade::board_versions moka::upgrade::service::board()
{
    moka::upgrade::board_versions versions;
    const esp_app_desc_t *const running = esp_app_get_description();
    versions.project = moka::upgrade::p::field_text(running->project_name);
    versions.running = moka::upgrade::p::field_text(running->version);
    for (const moka::firmware::slot &slot : moka::firmware::slot::all())
    {
        if (slot.state() == moka::firmware::slot_state::next)
            versions.next = moka::upgrade::p::field_text(slot.app().version);
        else if (slot.state() == moka::firmware::slot_state::failed)
            versions.failed = moka::upgrade::p::field_text(slot.app().version);
    }
    return versions;
}


// Закрытые

/**
 * @brief Обратный вызов таймера: передаёт его службе.
 * @param arg Служба.
 */
void moka::upgrade::service::tick_callback(void *arg)
{
    static_cast<moka::upgrade::service *>(arg)->on_tick();
}

/**
 * @brief Тело задачи проверки: проверяет и завершает задачу.
 * @param arg Служба.
 */
void moka::upgrade::service::work_task(void *arg)
{
    moka::upgrade::service *const self = static_cast<moka::upgrade::service *>(arg);
    self->work();
    self->_is_working = false;
    vTaskDelete(nullptr);
}

/**
 * @brief Решает, пора ли проверять, и если пора — запускает задачу проверки.
 *
 * Зовётся в задаче таймеров ESP-IDF каждые 30 с. Проверки нет, пока Wi-Fi
 * не подключён, адрес пуст, промежуток — 0 или прошивка работает «на
 * пробу». Первая — через минуту после подключения, следующая — через
 * промежуток после проверки, дошедшей до сервера, а если сервер не
 * ответил — через 10 минут.
 */
void moka::upgrade::service::on_tick()
{
    if (_is_working)
        return;

    const bool is_connected = _wifi.status().state == moka::wifi::station_state::connected;
    const std::int64_t now = esp_timer_get_time();
    {
        const std::lock_guard lock{_mutex};
        if (!is_connected)
        {
            _connected_us = 0;
            return;
        }
        if (_connected_us == 0)
            _connected_us = now;
        if (_url.empty() || _check_interval == 0)
            return;

        std::int64_t due = _last_check_us
            ? _last_check_us + _check_interval * moka::upgrade::p::US_PER_HOUR
            : _connected_us + moka::upgrade::p::FIRST_CHECK_DELAY_US;
        if (_last_attempt_us)
            due = std::max(due, _last_attempt_us + moka::upgrade::p::RETRY_DELAY_US);
        if (now < due)
            return;
    }
    if (moka::upgrade::p::is_running_on_trial())
        return;

    _is_working = true;
    if (xTaskCreatePinnedToCore(&moka::upgrade::service::work_task, "upgrade",
                                moka::upgrade::p::WORK_STACK, this,
                                moka::upgrade::p::WORK_PRIORITY, nullptr,
                                moka::upgrade::p::WORK_CORE)
        != pdPASS)
    {
        // Повторим на следующем тике: память могла освободиться.
        _is_working = false;
        MOKA_LOGI("Not enough memory for an upgrade check.");
        return;
    }
    const std::lock_guard lock{_mutex};
    _last_attempt_us = now;
}

/**
 * @brief Проверяет, нет ли новой прошивки, и ставит её, если так задано.
 *
 * Работает в задаче проверки. Слот занят обновлением из оболочки — проверка
 * ждёт следующего раза. Неудачи до начала записи — нет соединения, сервер
 * ответил не 200, это не образ — попадают только в журнал: о них не стоит
 * сообщать каждые сутки. О доступной прошивке служба сообщает один раз за
 * запуск, о записанной и о неудачной записи — каждый раз.
 */
void moka::upgrade::service::work()
{
    if (!_slot_mutex.try_lock())
        return;
    const std::lock_guard slot{_slot_mutex, std::adopt_lock};

    std::string url;
    bool is_auto = false;
    {
        const std::lock_guard lock{_mutex};
        url = _url;
        is_auto = _is_auto;
    }
    if (url.empty())
        return;

    moka::net::http_download download{url};
    const esp_err_t error = download.open();
    if (error != ESP_OK)
    {
        MOKA_LOGI("Upgrade check of %s failed: %s, HTTP %d.", url.c_str(), esp_err_to_name(error),
                  download.status());
        return;
    }

    // Обрыв: кусок кончился раньше, чем пришло всё тело ответа.
    esp_err_t read_error = ESP_OK;
    const moka::firmware::installer::reader_fn read =
        [&download, &read_error](std::span<std::uint8_t> data, std::string &) -> long
    {
        const int count = download.read(data);
        if (count > 0)
            return count;
        if (count == 0 && (download.size() >= 0 || download.is_complete()))
            return 0;
        read_error = count == -ESP_ERR_HTTP_EAGAIN ? ESP_ERR_TIMEOUT : ESP_FAIL;
        return -1;
    };

    const moka::upgrade::board_versions here = board();
    std::string version;
    bool is_installing = false;
    moka::firmware::installer installer;
    installer.set_head_handler(
        [&](const esp_app_desc_t &app)
        {
            {
                const std::lock_guard lock{_mutex};
                _last_check_us = esp_timer_get_time();
            }
            version = moka::upgrade::p::field_text(app.version);
            const moka::upgrade::verdict verdict =
                here.judge(moka::upgrade::p::field_text(app.project_name), version);
            if (verdict != moka::upgrade::verdict::newer)
            {
                MOKA_LOGI("Upgrade check: %s, nothing to install (verdict %d).", version.c_str(),
                          static_cast<int>(verdict));
                return false;
            }
            if (!is_auto)
            {
                announce(version);
                return false;
            }
            is_installing = true;
            return true;
        });
    installer.set_progress_handler(
        [this](std::size_t written, long size)
        {
            _progress = size > 0 ? static_cast<int>(written * 100 / static_cast<std::size_t>(size))
                                 : -1;
        });

    const moka::firmware::install_result result =
        installer.run(static_cast<long>(download.size()), read);
    _progress = -1;
    if (result == moka::firmware::install_result::done)
    {
        post({.type = moka::upgrade::event_type::installed, .version = version});
        return;
    }
    if (is_installing)
    {
        post({.type = moka::upgrade::event_type::failed,
              .version = version,
              .result = result,
              .error = result == moka::firmware::install_result::read_failed ? read_error
                                                                             : installer.error()});
        return;
    }
    if (result != moka::firmware::install_result::declined)
        MOKA_LOGI("Upgrade check of %s failed: result %d.", url.c_str(), static_cast<int>(result));
}

/**
 * @brief Сообщает, что доступна новая прошивка, — один раз на версию.
 * @param version Версия.
 */
void moka::upgrade::service::announce(const std::string &version)
{
    if (version == _announced)
        return;
    _announced = version;
    post({.type = moka::upgrade::event_type::available, .version = version});
}

/**
 * @brief Оставляет событие для оболочки, заменяя прежнее, о котором она не
 *        сообщила.
 * @param event Событие.
 */
void moka::upgrade::service::post(const moka::upgrade::event &event)
{
    const std::lock_guard lock{_mutex};
    _event = event;
}
