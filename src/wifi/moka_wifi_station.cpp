/**
 * @file moka_wifi_station.h
 * @brief Объявление станции Wi-Fi moka::wifi::station.
 */

/**
 * @file moka_wifi_station.cpp
 * @brief Станция Wi-Fi: подключение к сети, повторы, поиск сетей.
 */

#include "moka_wifi_station.h"

#include "moka_log.h"

#include <esp_log.h>
#include <esp_wifi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <algorithm>
#include <cstring>


/**
 * @class moka::wifi::station
 * @brief Станция Wi-Fi платы: подключается к сети, держит связь и ищет
 *        сети (раздел 7.10 документа об устройстве).
 *
 * Драйвер Wi-Fi запускается, только когда он нужен, — при подключении
 * (connect()) или поиске сетей (start_scan()), — и выключается
 * disconnect(): его память во внутренней ОЗУ нужна буферу кадра. Каждое
 * подключение начинается с нового сеанса драйвера: события прежнего
 * сеанса, которые ещё ждут в очереди, с событиями нового не путаются.
 *
 * Подключившись, станция держит связь: если она оборвётся, плата
 * подключается снова. Попыток подключиться — не больше
 * @c MAX_ATTEMPTS подряд и не дольше @c CONNECT_TIMEOUT_S: потом станция
 * сдаётся, и состояние говорит почему (moka::wifi::station_status).
 * Подключение идёт в фоне — в задачах Wi-Fi и цикла событий ESP-IDF на
 * ядре 0; что изменилось, оболочка узнаёт через take_change() и сообщает
 * перед приглашением.
 *
 * Методы вызывает одна задача — оболочка, а при запуске приложение, пока
 * оболочки ещё нет. Обработчики событий и таймер работают в других
 * задачах, поэтому общие поля они меняют под замком. Драйвер они тоже
 * вызывают под замком, а stop() берёт замок, прежде чем выключить драйвер:
 * так драйвер не выключается посреди их вызова.
 */


namespace
{

/** @brief Метка журнала файла: её берут макросы MOKA_LOGE … MOKA_LOGD (moka_log.h). */
constexpr const char *MOKA_LOG_TAG = "station";

}


namespace moka::wifi::p
{

/**
 * @brief Метки журнала драйвера Wi-Fi и сети ESP-IDF.
 *
 * На экран из них попадают только ошибки: о подключении сообщает сама
 * оболочка, а сообщения драйвера сбивали бы строку, которую набирают.
 */
constexpr const char *QUIET_TAGS[] = {"wifi", "wifi_init", "phy_init", "esp_netif_handlers"};

/** @brief Сколько ждать события о конце прерванного поиска сетей, мс. */
constexpr int SCAN_STOP_WAIT_MS = 500;

/** @brief Шаг этого ожидания, мс. */
constexpr int SCAN_STOP_STEP_MS = 10;

}


// Открытые

/**
 * @brief Создаёт станцию; драйвер Wi-Fi не запускается.
 */
moka::wifi::station::station()
    : _mutex{}
    , _netif{nullptr}
    , _timer{nullptr}
    , _wifi_handler{nullptr}
    , _ip_handler{nullptr}
    , _is_prepared{false}
    , _is_started{false}
    , _is_wanted{false}
    , _is_leaving{false}
    , _is_scan_done{false}
    , _is_changed{false}
    , _attempts{0}
    , _status{}
{
}

/**
 * @brief Выключает Wi-Fi и убирает обработчики событий и таймер.
 *
 * На практике не вызывается: приложение живёт, пока плата включена.
 */
moka::wifi::station::~station()
{
    stop();
    if (_wifi_handler)
        esp_event_handler_instance_unregister(WIFI_EVENT, ESP_EVENT_ANY_ID, _wifi_handler);
    if (_ip_handler)
        esp_event_handler_instance_unregister(IP_EVENT, IP_EVENT_STA_GOT_IP, _ip_handler);
    if (_timer)
        esp_timer_delete(_timer);
}

/**
 * @brief Начинает подключаться к сети; итог приходит потом (status()).
 *
 * Драйвер запускается заново, даже если он работал, и подключается к
 * сети с этим именем; из нескольких точек доступа с одним именем — к
 * самой громкой. С паролем станция принимает защиту не слабее WPA2, без
 * пароля — открытую сеть.
 *
 * @param network Имя сети, до 32 байтов.
 * @param password Пароль, до 64 знаков; пусто — открытая сеть.
 * @return @c ESP_OK, если подключение началось; иначе ошибка ESP-IDF —
 *         например, @c ESP_ERR_NO_MEM, если драйверу не хватило памяти, —
 *         и станция в состоянии @c failed с этой ошибкой.
 */
esp_err_t moka::wifi::station::connect(std::string_view network, std::string_view password)
{
    stop();
    esp_err_t error = start();
    if (error == ESP_OK)
    {
        wifi_config_t config{};
        std::memcpy(config.sta.ssid, network.data(),
                    std::min(network.size(), sizeof(config.sta.ssid)));
        std::memcpy(config.sta.password, password.data(),
                    std::min(password.size(), sizeof(config.sta.password)));
        // С паролем — не слабее WPA2: так ESP-IDF сделал бы и сам, но с
        // предупреждением в журнале.
        config.sta.threshold.authmode = password.empty() ? WIFI_AUTH_OPEN : WIFI_AUTH_WPA2_PSK;
        config.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
        config.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;
        config.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;
        error = esp_wifi_set_config(WIFI_IF_STA, &config);
    }
    if (error == ESP_OK)
    {
        std::lock_guard<std::mutex> lock{_mutex};
        _is_wanted = true;
        _attempts = 1;
        _status = moka::wifi::station_status{};
        _status.state = moka::wifi::station_state::connecting;
        _status.network.assign(network);
        restart_timer();
        error = esp_wifi_connect();
        if (error != ESP_OK)
        {
            _is_wanted = false;
            esp_timer_stop(_timer);
        }
    }
    if (error != ESP_OK)
    {
        stop();
        fail(network, error);
    }
    return error;
}

/**
 * @brief Отключается от сети и выключает радио: память драйвера
 *        освобождается, состояние — @c off.
 */
void moka::wifi::station::disconnect()
{
    stop();
}

/**
 * @brief Начинает искать сети; конец поиска покажет is_scan_done().
 *
 * Если радио выключено, драйвер запускается; после поиска finish_scan()
 * снова выключит его, если связь не нужна. Пока станция подключается,
 * искать нельзя.
 *
 * @return @c ESP_OK; @c ESP_ERR_WIFI_STATE, если станция подключается;
 *         другая ошибка ESP-IDF — например, @c ESP_ERR_NO_MEM.
 */
esp_err_t moka::wifi::station::start_scan()
{
    esp_err_t error = start();
    if (error != ESP_OK)
        return error;
    {
        std::lock_guard<std::mutex> lock{_mutex};
        _is_scan_done = false;
    }
    wifi_scan_config_t config{};
    config.show_hidden = true;
    error = esp_wifi_scan_start(&config, false);
    if (error != ESP_OK)
        finish_scan();
    return error;
}

/**
 * @brief Сообщает, закончился ли поиск сетей.
 * @return @c true, если драйвер сообщил о конце поиска.
 */
bool moka::wifi::station::is_scan_done()
{
    std::lock_guard<std::mutex> lock{_mutex};
    return _is_scan_done;
}

/**
 * @brief Отдаёт сети, которые нашёл поиск, — не больше @c MAX_NETWORKS.
 * @param records Сети в том порядке, в каком их отдал драйвер.
 * @return @c ESP_OK или ошибка ESP-IDF; тогда @p records пуст.
 */
esp_err_t moka::wifi::station::scan_results(moka::external_vector<wifi_ap_record_t> &records)
{
    records.clear();
    std::uint16_t count = 0;
    esp_err_t error = esp_wifi_scan_get_ap_num(&count);
    if (error != ESP_OK || count == 0)
        return error;
    count = std::min<std::uint16_t>(count, MAX_NETWORKS);
    records.resize(count);
    error = esp_wifi_scan_get_ap_records(&count, records.data());
    records.resize(error == ESP_OK ? count : 0);
    return error;
}

/**
 * @brief Заканчивает поиск сетей: прерывает его, если он идёт, освобождает
 *        список сетей драйвера и выключает радио, если связь не нужна.
 *
 * О прерванном поиске драйвер тоже сообщает событием: метод ждёт его до
 * @c moka::wifi::p::SCAN_STOP_WAIT_MS, чтобы оно не досталось следующему
 * поиску.
 */
void moka::wifi::station::finish_scan()
{
    if (_is_started && !is_scan_done() && esp_wifi_scan_stop() == ESP_OK)
    {
        for (int waited = 0; waited < moka::wifi::p::SCAN_STOP_WAIT_MS && !is_scan_done();
             waited += moka::wifi::p::SCAN_STOP_STEP_MS)
            vTaskDelay(pdMS_TO_TICKS(moka::wifi::p::SCAN_STOP_STEP_MS));
    }
    if (_is_started)
        esp_wifi_clear_ap_list();

    bool is_wanted = false;
    {
        std::lock_guard<std::mutex> lock{_mutex};
        is_wanted = _is_wanted;
    }
    if (!is_wanted)
        stop();
}

/**
 * @brief Возвращает снимок состояния станции.
 * @return Состояние.
 */
moka::wifi::station_status moka::wifi::station::status()
{
    std::lock_guard<std::mutex> lock{_mutex};
    return _status;
}

/**
 * @brief Сообщает, изменилось ли состояние так, что о нём стоит сказать, и
 *        забывает об этом.
 *
 * Такие изменения — подключение (адрес получен), обрыв связи и отказ
 * подключиться; о них оболочка сообщает перед приглашением, а слова,
 * которые сами выводят итог, забирают изменение, чтобы оно не
 * повторилось.
 *
 * @return @c true, если с прошлого вызова состояние так изменилось.
 */
bool moka::wifi::station::take_change()
{
    std::lock_guard<std::mutex> lock{_mutex};
    const bool is_changed = _is_changed;
    _is_changed = false;
    return is_changed;
}

/**
 * @brief Возвращает силу сигнала сети, к которой плата подключена.
 * @return Сигнал, дБм; 0, если плата не подключена.
 */
int moka::wifi::station::signal()
{
    wifi_ap_record_t record{};
    if (!_is_started || esp_wifi_sta_get_ap_info(&record) != ESP_OK)
        return 0;
    return record.rssi;
}

/**
 * @brief Оставляет на экране из сообщений драйвера Wi-Fi и сети только
 *        ошибки (moka::wifi::p::QUIET_TAGS).
 *
 * @c esp_log_level_set("*", …) забывает уровни отдельных меток, поэтому
 * приложение вызывает этот метод снова, когда задаёт уровень журнала.
 */
void moka::wifi::station::quiet_log()
{
    for (const char *tag : moka::wifi::p::QUIET_TAGS)
        esp_log_level_set(tag, ESP_LOG_ERROR);
}


// Закрытые

/**
 * @brief Обработчик событий Wi-Fi и сети; работает в задаче цикла событий
 *        ESP-IDF.
 *
 * Событие «станция запущена» начинает новый сеанс драйвера: события до
 * него — от прежнего (@c _is_leaving).
 *
 * @param arg Станция.
 * @param base Источник события: @c WIFI_EVENT или @c IP_EVENT.
 * @param id Событие.
 * @param data Данные события.
 */
void moka::wifi::station::event_handler(void *arg, esp_event_base_t base, std::int32_t id,
                                        void *data)
{
    moka::wifi::station &station = *static_cast<moka::wifi::station *>(arg);
    if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP)
    {
        station.on_got_ip(*static_cast<const ip_event_got_ip_t *>(data));
        return;
    }
    if (base != WIFI_EVENT)
        return;

    switch (id)
    {
    case WIFI_EVENT_STA_START:
    {
        std::lock_guard<std::mutex> lock{station._mutex};
        station._is_leaving = false;
        break;
    }
    case WIFI_EVENT_SCAN_DONE:
    {
        std::lock_guard<std::mutex> lock{station._mutex};
        if (!station._is_leaving)
            station._is_scan_done = true;
        break;
    }
    case WIFI_EVENT_STA_DISCONNECTED:
        station.on_disconnected(*static_cast<const wifi_event_sta_disconnected_t *>(data));
        break;
    default:
        break;
    }
}

/**
 * @brief Таймер подключения (esp_timer): плата пробовала подключиться
 *        @c CONNECT_TIMEOUT_S.
 * @param arg Станция.
 */
void moka::wifi::station::timeout_handler(void *arg)
{
    static_cast<moka::wifi::station *>(arg)->on_timeout();
}

/**
 * @brief Готовит то, что нужно любому сеансу драйвера, — один раз: стек
 *        сети, цикл событий ESP-IDF, обработчики событий станции и таймер.
 * @return @c ESP_OK или ошибка ESP-IDF.
 */
esp_err_t moka::wifi::station::prepare()
{
    if (_is_prepared)
        return ESP_OK;

    esp_err_t error = esp_netif_init();
    if (error == ESP_OK)
    {
        error = esp_event_loop_create_default();
        // Цикл событий по умолчанию мог создать кто-то раньше.
        if (error == ESP_ERR_INVALID_STATE)
            error = ESP_OK;
    }
    if (error == ESP_OK && !_wifi_handler)
        error = esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                                    &moka::wifi::station::event_handler, this,
                                                    &_wifi_handler);
    if (error == ESP_OK && !_ip_handler)
        error = esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                                    &moka::wifi::station::event_handler, this,
                                                    &_ip_handler);
    if (error == ESP_OK && !_timer)
    {
        const esp_timer_create_args_t args{.callback = &moka::wifi::station::timeout_handler,
                                           .arg = this,
                                           .dispatch_method = ESP_TIMER_TASK,
                                           .name = "wifi",
                                           .skip_unhandled_events = false};
        error = esp_timer_create(&args, &_timer);
    }
    if (error != ESP_OK)
    {
        MOKA_LOGE("Wi-Fi not prepared: %s.", esp_err_to_name(error));
        return error;
    }
    _is_prepared = true;
    return ESP_OK;
}

/**
 * @brief Запускает драйвер Wi-Fi станцией, если он не запущен: сетевой
 *        интерфейс, драйвер, радио.
 *
 * Буферы драйвера и сети ESP-IDF берёт из PSRAM, кроме тех, что нужны
 * DMA радио (sdkconfig.defaults).
 *
 * @return @c ESP_OK или ошибка ESP-IDF; тогда драйвер не запущен.
 */
esp_err_t moka::wifi::station::start()
{
    if (_is_started)
        return ESP_OK;
    esp_err_t error = prepare();
    if (error != ESP_OK)
        return error;

    quiet_log();
    _netif = esp_netif_create_default_wifi_sta();
    const wifi_init_config_t config = WIFI_INIT_CONFIG_DEFAULT();
    error = esp_wifi_init(&config);
    if (error == ESP_OK)
    {
        error = esp_wifi_set_mode(WIFI_MODE_STA);
        if (error == ESP_OK)
            error = esp_wifi_start();
        if (error != ESP_OK)
            esp_wifi_deinit();
    }
    if (error != ESP_OK)
    {
        esp_netif_destroy_default_wifi(_netif);
        _netif = nullptr;
        return error;
    }
    _is_started = true;

    std::lock_guard<std::mutex> lock{_mutex};
    if (_status.state == moka::wifi::station_state::off)
        _status.state = moka::wifi::station_state::idle;
    return ESP_OK;
}

/**
 * @brief Выключает драйвер Wi-Fi, если он запущен: связь рвётся, память
 *        драйвера освобождается, состояние — @c off.
 *
 * Сначала под замком отмечается, что связь не нужна и сеанс кончается:
 * обработчик события, который уже решил подключиться снова, к этому
 * времени закончил вызов драйвера, а новые попытки не начнутся.
 */
void moka::wifi::station::stop()
{
    if (!_is_started)
        return;
    if (_timer)
        esp_timer_stop(_timer);
    {
        std::lock_guard<std::mutex> lock{_mutex};
        _is_wanted = false;
        _is_leaving = true;
    }
    esp_wifi_disconnect();
    esp_wifi_stop();
    esp_wifi_deinit();
    esp_netif_destroy_default_wifi(_netif);
    _netif = nullptr;
    _is_started = false;

    std::lock_guard<std::mutex> lock{_mutex};
    _status = moka::wifi::station_status{};
    _is_scan_done = false;
    _is_changed = false;
}

/**
 * @brief Отмечает, что подключиться не удалось из-за ошибки ESP-IDF.
 * @param network Сеть.
 * @param error Ошибка.
 */
void moka::wifi::station::fail(std::string_view network, esp_err_t error)
{
    std::lock_guard<std::mutex> lock{_mutex};
    _status = moka::wifi::station_status{};
    _status.state = moka::wifi::station_state::failed;
    _status.network.assign(network);
    _status.error = error;
    _is_changed = true;
}

/**
 * @brief Связь оборвалась или подключиться не удалось.
 *
 * Если связь не нужна или это прежний сеанс драйвера, ничего не
 * делается. Оборвалась связь, которая была, — плата подключается заново,
 * с новым счётом попыток и временем. Не удалась попытка — следующая, пока
 * их меньше @c MAX_ATTEMPTS; потом станция сдаётся.
 *
 * @param event Данные события: почему связь оборвалась.
 */
void moka::wifi::station::on_disconnected(const wifi_event_sta_disconnected_t &event)
{
    std::lock_guard<std::mutex> lock{_mutex};
    if (_is_leaving || !_is_wanted)
        return;

    _status.reason = event.reason;
    _status.address = {};
    if (_status.state == moka::wifi::station_state::connected)
    {
        _status.state = moka::wifi::station_state::connecting;
        _status.is_reconnecting = true;
        _attempts = 1;
        _is_changed = true;
        restart_timer();
    }
    else if (_attempts < MAX_ATTEMPTS)
        ++_attempts;
    else
    {
        _status.state = moka::wifi::station_state::failed;
        _is_wanted = false;
        _is_changed = true;
        esp_timer_stop(_timer);
        return;
    }
    esp_wifi_connect();
}

/**
 * @brief Станция получила адрес: плата подключена.
 * @param event Данные события: адрес.
 */
void moka::wifi::station::on_got_ip(const ip_event_got_ip_t &event)
{
    std::lock_guard<std::mutex> lock{_mutex};
    if (_is_leaving || !_is_wanted)
        return;
    esp_timer_stop(_timer);
    _status.state = moka::wifi::station_state::connected;
    _status.address = event.ip_info.ip;
    _status.is_reconnecting = false;
    _status.reason = 0;
    _attempts = 0;
    _is_changed = true;
}

/**
 * @brief Время подключения вышло: станция сдаётся.
 *
 * Так кончается и подключение, при котором адрес не пришёл: связь с
 * точкой доступа есть, а сервер адресов (DHCP) молчит.
 */
void moka::wifi::station::on_timeout()
{
    std::lock_guard<std::mutex> lock{_mutex};
    if (!_is_wanted || _status.state != moka::wifi::station_state::connecting)
        return;
    _status.state = moka::wifi::station_state::failed;
    _status.error = ESP_ERR_TIMEOUT;
    _is_wanted = false;
    _is_changed = true;
    esp_wifi_disconnect();
}

/**
 * @brief Заново заводит таймер подключения на @c CONNECT_TIMEOUT_S;
 *        вызывается под замком.
 */
void moka::wifi::station::restart_timer()
{
    esp_timer_stop(_timer);
    esp_timer_start_once(_timer, static_cast<std::uint64_t>(CONNECT_TIMEOUT_S) * 1000000);
}
