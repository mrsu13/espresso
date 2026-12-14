/**
 * @file moka_app.h
 * @brief Объявление класса приложения moka::app.
 */

/**
 * @file moka_app.cpp
 * @brief Приложение: терминал, сведения о плате при запуске и оболочка Форта.
 */

#include "moka_app.h"

#include "moka_base_property.h"
#include "moka_esp32.h"
#include "moka_firmware_slot.h"
#include "moka_log.h"
#include "moka_log_journal.h"
#include "moka_shell_properties.h"

// ff.h есть и у FatFs из ESP-IDF, поэтому главный заголовок ff — по пути
// от src/3rdparty.
#include <ff/src/ff.h>

#include <esp_app_desc.h>
#include <esp_chip_info.h>
#include <esp_flash.h>
#include <esp_heap_caps.h>
#include <esp_idf_version.h>
#include <esp_log.h>
#include <esp_mac.h>
#include <esp_ota_ops.h>
#include <esp_psram.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <sdkconfig.h>

#include <array>
#include <cinttypes>
#include <cstdio>
#include <string>


/**
 * @class moka::app
 * @brief Приложение прошивки для платы LilyGO TTGO VGA32 v1.4.
 *
 * При создании настраивает кнопку K1, монтирует SD-карту, если она
 * вставлена, запускает терминал moka::vt::terminal (монитор VGA,
 * клавиатура PS/2, UART0), выводит на него сведения о плате и запускает
 * оболочку Форта moka::shell::forth. Затем
 * exec() в бесконечном цикле вызывает dispatch(), которая опрашивает
 * кнопку: короткое нажатие K1 прерывает код Форта, долгое заново ищет
 * клавиатуру и мышь (раздел 12 документа об устройстве).
 */


namespace
{

/** @brief Метка журнала файла: её берут макросы MOKA_LOGE … MOKA_LOGD (moka_log.h). */
constexpr const char *MOKA_LOG_TAG = "app";

}


namespace moka::p
{

/**
 * @brief Кнопка K1 платы TTGO VGA32 v1.4.
 *
 * Вывод только на вход, с внешней подтяжкой к питанию (10 кОм): нажатая
 * кнопка замыкает его на землю. Вторая кнопка платы, K2, — сброс.
 */
constexpr gpio_num_t BUTTON_GPIO = GPIO_NUM_36;

/**
 * @brief Период опроса кнопки K1, мс.
 *
 * Нажатие кнопки засчитывается, когда уровень держится несколько периодов
 * подряд (подавление дребезга, см. moka::button::pressed()).
 */
constexpr int POLL_PERIOD_MS = 10;

/**
 * @brief Сколько держат K1 для долгого нажатия, мкс.
 *
 * Нажатие короче — короткое; предварительно, уточнит опыт (раздел 14
 * документа об устройстве).
 */
constexpr std::int64_t LONG_PRESS_US = 1000000;

/**
 * @brief Сколько опросов подряд держат K1 при запуске, чтобы свойства
 *        получили значения по умолчанию: 10 — 0,1 с.
 *
 * Одна помеха на входе — не нажатие: сохранённые свойства она не сотрёт.
 */
constexpr int RESET_CHECK_POLLS = 10;

}


// Открытые

/**
 * @brief Создаёт приложение.
 *
 * Конструктор кнопки настраивает её вывод. Первым запускается журнал во
 * флеш-памяти (moka::log::journal): он делает запись о запуске, а журнал
 * другой сборки прошивки стирает. Затем монтируется SD-карта —
 * без неё оболочка держит историю строк только в памяти, — из NVS
 * читаются свойства (moka::base_property::load_all()), а если K1 держат,
 * пока плата запускается, свойства получают значения по умолчанию
 * (moka::base_property::reset_all(), is_reset_requested()); их берут журнал
 * и часы (moka::clock::service), которые ждут подключения Wi-Fi, чтобы
 * спросить время у серверов времени. Если свойство
 * @c wifi.network не пустое, станция Wi-Fi начинает подключаться к сети в
 * фоне. Запускается терминал — VGA в видеорежиме свойства @c video.mode,
 * PS/2, UART0, — на него выводятся сведения о плате (см. hello(); объём
 * свободной памяти в них учитывает память терминала и Wi-Fi), затем
 * фоновая проверка обновлений (moka::upgrade::service) и оболочка Форта.
 */
moka::app::app()
    : _button{moka::p::BUTTON_GPIO, "K1"}
    , _terminal{}
    , _wifi{}
    , _upgrade{_wifi}
    , _clock{}
    , _shell{_terminal, _sd_card, _wifi, _upgrade, _clock}
    , _press_start_us{0}
    , _is_press_pending{false}
{
    // Журнал во флеш-памяти — первым: так в нём и сообщения запуска.
    moka::log::journal &journal = moka::log::journal::instance();
    journal.start();
    if (journal.was_cleared())
        report_rollback();

    // K1 держат, пока плата запускается (нажали K2 — сброс — или включили
    // питание): свойства получат значения по умолчанию. Кнопка
    // проверяется первой, чтобы её не нужно было держать долго.
    const bool is_reset = is_reset_requested();

    // Карта памяти (CS 13, MOSI 12, MISO 2, CLK 14) монтируется до
    // терминала: без карты ESP-IDF сообщает в журнал об ошибках, а до
    // запуска терминала журнал идёт только в UART0, мимо экрана.
    if (!_sd_card.mount())
        MOKA_LOGW("No SD card.");

    // Свойства читаются до терминала: с видеорежимом свойства video.mode он
    // и запускается. Без хранилища у свойств значения по умолчанию.
    if ((is_reset ? moka::base_property::reset_all() : moka::base_property::load_all())
        != ESP_OK)
        MOKA_LOGW("Properties not loaded; defaults are used.");
    journal.use_properties();
    // Часы ждут подключения Wi-Fi, чтобы спросить время у серверов, — их
    // обработчик событий должен появиться раньше подключения.
    _clock.start();

    // Wi-Fi: если сеть задана, плата подключается к ней в фоне, а итог
    // оболочка сообщит перед приглашением. Драйвер запускается до
    // терминала: его память во внутренней ОЗУ занята раньше, чем буфер
    // кадра берёт свою, — иначе в больших видеорежимах её могло бы не
    // остаться (раздел 7.10 документа об устройстве).
    const std::string &network = moka::shell::properties::wifi_network.value();
    if (!network.empty())
        _wifi.connect(network, moka::shell::properties::wifi_password.value());

    // Буфер кадра оставляет в куче память Форта и запас, как при смене
    // видеорежима свойством video.mode: иначе видеорежим с большим буфером
    // кадра отнял бы память у Форта ещё до его запуска.
    const int mode = moka::shell::properties::video_mode.value();
    _terminal.set_heap_reserve(_shell.heap_reserve());
    _terminal.begin(mode);
    hello();
    if (is_reset)
        MOKA_LOGW("Properties reset to defaults: K1 was held at startup.");
    if (_terminal.rows() < _terminal.full_rows())
        MOKA_LOGW("Not enough memory for the whole image of video mode %d: %d rows of %d.",
                  mode, _terminal.rows(), _terminal.full_rows());

    // Журнал ESP-IDF теперь идёт через терминал, и на экран из него
    // попадают только предупреждения и ошибки (раздел 6.4 документа об
    // устройстве); сообщения Moka отбирает журнал moka::log (раздел 7.11).
    esp_log_level_set("*", ESP_LOG_WARN);
    // Уровень «*» забыл уровни меток: сообщения драйвера Wi-Fi снова
    // оставляются только ошибками.
    moka::wifi::station::quiet_log();

    MOKA_LOGD("Pins: button K1 GPIO%d.", static_cast<int>(moka::p::BUTTON_GPIO));
    MOKA_LOGD("Application initialized.");
    // Проверка обновлений берёт значения свойств до того, как их может
    // поменять оболочка, а дальше получает новые от обработчиков изменения.
    _upgrade.start();
    _shell.start();
}

/**
 * @brief Завершает работу приложения.
 *
 * На практике не вызывается: exec() не возвращает управление.
 */
moka::app::~app()
{
    MOKA_LOGD("Application finished.");
}

/**
 * @brief Выполняет один шаг основного цикла.
 *
 * Ждёт период moka::p::POLL_PERIOD_MS и опрашивает кнопку K1. Во время
 * проверки платы нажатие K1 сразу достаётся ей
 * (moka::shell::forth::button_pressed()). В остальное время
 * нажатие, которое отпустили раньше moka::p::LONG_PRESS_US, — короткое:
 * оно прерывает выполняющийся код Форта и сбрасывает непрочитанный ввод,
 * как Ctrl+C (moka::vt::terminal::interrupt()), а если прерывать нечего,
 * отвечает звонком. Долгое нажатие, как только кнопку продержали
 * moka::p::LONG_PRESS_US, отвечает звонком, и терминал заново ищет
 * клавиатуру и мышь, подключённые после запуска
 * (moka::vt::terminal::check_devices()).
 */
void moka::app::dispatch()
{
    // Задержка задаёт период опроса и отдаёт процессор другим задачам,
    // в том числе задаче простоя, за которой следит сторожевой таймер.
    vTaskDelay(pdMS_TO_TICKS(moka::p::POLL_PERIOD_MS));

    if (_button.pressed())
    {
        _press_start_us = esp_timer_get_time();
        _is_press_pending = !_shell.button_pressed();
        return;
    }
    if (!_is_press_pending)
        return;

    if (_button.is_down())
    {
        // Кнопку ещё держат: нажатие станет долгим, когда пройдёт порог.
        if (esp_timer_get_time() - _press_start_us < moka::p::LONG_PRESS_US)
            return;
        _is_press_pending = false;
        _terminal.write("\a");
        _terminal.check_devices();
        return;
    }

    // Кнопку отпустили до порога: нажатие короткое.
    _is_press_pending = false;
    if (!_terminal.interrupt())
        _terminal.write("\a");
}

/**
 * @brief Запускает основной цикл приложения.
 *
 * Не возвращает управление.
 */
void moka::app::exec()
{
    while (true)
        dispatch();
}


// Закрытые

/**
 * @brief Выводит на терминал заставку со сведениями о плате.
 *
 * Слева — гейзерная кофеварка с надписью «Moka»: крышка с шишечкой,
 * носик, ручка, гранёные верхняя и нижняя части и пояс резьбы между
 * ними. Справа — версия прошивки и слот, из которого она работает, корпус
 * и ревизия чипа, число ядер, радиоинтерфейсы, объём флеш-памяти и PSRAM,
 * общий и свободный объём памяти, карта памяти, MAC-адрес, версии ESP-IDF
 * и движка ff.
 */
void moka::app::hello()
{
    // Строка формата для printf: каждая строка — кусок рисунка и одно
    // поле сведений.
    static const char *const BANNER_FMT =
R"(          _              Version .... %s, %s
    _____(_)_____        Chip ....... %s
 __/_____________\___.   Silicon .... v%d.%d
 \_|    :   :    |   |   CPU cores .. %d
    \   :   :   /    |   Wireless ... %s
     \  :   :  /____/    Flash ...... %s
      \_:___:_/          PSRAM ...... %s
      |_______|          RAM ........ %zu kB
      / :   : \          RAM free ... %zu kB
     /  :   :  \         SD card .... %s
    /   :   :   \        MAC ........ %02x:%02x:%02x:%02x:%02x:%02x
   /____:___:____\       ESP-IDF .... %s
        Moka             ff ......... %s
)";

    esp_chip_info_t info;
    esp_chip_info(&info);

    // Корпус известен только для ESP32; для других чипов выводится имя
    // цели сборки.
    const moka::chip_package package = moka::detected_chip_package();
    const char *const chip = package == moka::chip_package::unknown
        ? CONFIG_IDF_TARGET
        : moka::chip_package_name(package);

    // Радиоинтерфейсы — по флагам возможностей чипа.
    std::string wireless;
    {
        const struct
        {
            std::uint32_t feature;
            const char *name;
        } features[] = {
            {CHIP_FEATURE_WIFI_BGN, "Wi-Fi"},
            {CHIP_FEATURE_BT, "BT"},
            {CHIP_FEATURE_BLE, "BLE"},
            {CHIP_FEATURE_IEEE802154, "802.15.4"},
        };

        for (const auto &f : features)
        {
            if (info.features & f.feature)
            {
                if (!wireless.empty())
                    wireless += '/';
                wireless += f.name;
            }
        }

        if (wireless.empty())
            wireless = "none";
    }

    // Объём самой микросхемы флеш-памяти, а не размер из настроек проекта.
    char flash[48];
    {
        std::uint32_t size = 0;
        if (esp_flash_get_physical_size(nullptr, &size) == ESP_OK)
            std::snprintf(flash, sizeof(flash), "%" PRIu32 " MB %s", size / (1024 * 1024),
                          (info.features & CHIP_FEATURE_EMB_FLASH) ? "embedded" : "external");
        else
            std::snprintf(flash, sizeof(flash), "%s", "unknown");
    }

    // PSRAM: объём микросхемы, которую ESP-IDF нашёл при запуске, и сколько
    // её в куче. У ESP32 в адресное пространство попадают 4 МБ, поэтому
    // куча PSRAM меньше микросхемы на 8 МБ; без кучи PSRAM программа её не
    // использует.
    char psram[48];
    {
#if CONFIG_SPIRAM
        const size_t size = esp_psram_is_initialized() ? esp_psram_get_size() : 0;
        const size_t heap = heap_caps_get_total_size(MALLOC_CAP_SPIRAM);
        const char *const where =
            (info.features & CHIP_FEATURE_EMB_PSRAM) ? "embedded" : "external";
        if (!size)
            std::snprintf(psram, sizeof(psram), "%s", "not found");
        else if (heap)
            std::snprintf(psram, sizeof(psram), "%zu MB %s, %zu MB used", size / (1024 * 1024),
                          where, (heap + 512 * 1024) / (1024 * 1024));
        else
            std::snprintf(psram, sizeof(psram), "%zu MB %s, not used", size / (1024 * 1024), where);
#else
        std::snprintf(psram, sizeof(psram), "%s", "not enabled");
#endif
    }

    char sdcard[48];
    {
        if (_sd_card.mounted())
            std::snprintf(sdcard, sizeof(sdcard), "%" PRIu64 " MB",
                          _sd_card.capacity() / (1024 * 1024));
        else
            std::snprintf(sdcard, sizeof(sdcard), "%s", "No SD card");
    }

    // Заводской MAC-адрес из eFuse; в QEMU он нулевой.
    std::uint8_t mac[6] = {};
    esp_efuse_mac_get_default(mac);

    const esp_app_desc_t *const desc = esp_app_get_description();

    // Слот, из которого работает прошивка (раздел 7.9 документа об
    // устройстве): после обновления он меняется, а после возврата к прежней
    // прошивке — меняется обратно.
    const esp_partition_t *const partition = esp_ota_get_running_partition();
    const char *const slot = partition ? partition->label : "?";

    // Ревизия в esp_chip_info_t записана как MXX: 301 означает v3.1.
    // Память — внутренняя куча с 32-битным доступом, включая IRAM; PSRAM
    // показана выше. Буфер статический: стек главной задачи — всего 3,5 КБ.
    static std::array<char, 1024> text;
    std::snprintf(text.data(), text.size(), BANNER_FMT, desc->version, slot, chip,
                  info.revision / 100, info.revision % 100, info.cores, wireless.c_str(), flash,
                  psram,
                  heap_caps_get_total_size(MALLOC_CAP_32BIT | MALLOC_CAP_INTERNAL) / 1024,
                  heap_caps_get_free_size(MALLOC_CAP_32BIT | MALLOC_CAP_INTERNAL) / 1024, sdcard,
                  mac[0], mac[1], mac[2], mac[3], mac[4], mac[5], esp_get_idf_version(),
                  ff_version());
    _terminal.write(text.data());

    MOKA_LOGD("Package %s, features 0x%08" PRIx32 ", largest free block %zu bytes.",
              moka::chip_package_name(package), info.features,
              heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL));
}

/**
 * @brief Пишет в журнал о прошивке, которая не запустилась.
 *
 * Зовётся, когда журнал другой сборки стёрт при запуске: после отката
 * прежняя прошивка стирает и записи той, что не запустилась, и что
 * случилось, видно только по слоту, в котором она осталась.
 */
void moka::app::report_rollback()
{
    for (const moka::firmware::slot &slot : moka::firmware::slot::all())
        if (slot.state() == moka::firmware::slot_state::failed)
            MOKA_LOGW("Firmware %.32s in %s failed to start; the previous firmware runs.",
                      slot.app().version, slot.label());
}

/**
 * @brief Проверяет, держат ли K1, пока плата запускается, — просьбу дать
 *        свойствам значения по умолчанию.
 *
 * Кнопка, нажатая при запуске, нажатием не считается (moka::button), так
 * что ни прерывания, ни долгого нажатия эта просьба не даёт. Кнопку
 * опрашивают @c moka::p::RESET_CHECK_POLLS раз с периодом опроса: если её
 * отпустили — или её «нажала» помеха на входе, — moka::button::pressed()
 * после подавления дребезга примет её отпущенной. Если кнопку держат,
 * проверка занимает 0,1 с, если нет — нисколько.
 *
 * @return @c true, если K1 держали всё это время.
 */
bool moka::app::is_reset_requested()
{
    for (int poll = 0; poll < moka::p::RESET_CHECK_POLLS && _button.is_down(); ++poll)
    {
        vTaskDelay(pdMS_TO_TICKS(moka::p::POLL_PERIOD_MS));
        static_cast<void>(_button.pressed());
    }
    return _button.is_down();
}
