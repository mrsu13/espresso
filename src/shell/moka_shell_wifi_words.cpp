/**
 * @file moka_shell_wifi_words.h
 * @brief Объявление слов Wi-Fi moka::shell::wifi_words.
 */

/**
 * @file moka_shell_wifi_words.cpp
 * @brief Слова Форта для Wi-Fi: состояние и сети, подключение и отключение.
 */

#include "moka_shell_wifi_words.h"

#include "moka_external_allocator.h"
#include "moka_shell_forth.h"
#include "moka_shell_properties.h"
#include "moka_vt_style.h"
#include "moka_vt_utf8.h"
#include "moka_wifi_station.h"

#include <esp_wifi.h>

#include <algorithm>
#include <array>
#include <cinttypes>
#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>


/**
 * @class moka::shell::wifi_words
 * @brief Слова Форта для Wi-Fi (раздел 7.10 документа об устройстве).
 *
 * @c .wifi выводит состояние Wi-Fi и сети, которые слышит плата;
 * @c wifi-connect подключается к сети из свойств @c wifi.network и
 * @c wifi.password и ждёт итога; @c wifi-disconnect отключается и
 * выключает радио. Подключение идёт в фоне — в станции moka::wifi::station,
 * — и о том, что с ним стало, оболочка сообщает перед приглашением
 * (report_change()): так сообщение не сбивает набираемую строку.
 *
 * Слова работают через оболочку moka::shell::forth — контекст движка
 * (ff_context()): она даёт станцию, выводит текст и замечает прерывание.
 * Ожидание — поиск сетей и подключение — прерывают Ctrl+C и K1:
 * исключение −28. Неудачное подключение — исключение −37, ошибка
 * ввода-вывода (своего кода для сети в стандарте Forth нет), а нехватка
 * памяти — −59.
 */


namespace moka::shell::p
{

/** @brief Код исключения «ошибка ввода-вывода» по стандарту Forth: сети не удалось сделать своё. */
constexpr std::int64_t NETWORK_ERROR = -37;

/** @brief Код исключения «не удалось выделить память» по стандарту Forth (ALLOCATE). */
constexpr std::int64_t ALLOCATE_ERROR = -59;

/** @brief Шаг ожидания поиска сетей и подключения, мс: между шагами слова замечают прерывание. */
constexpr int WIFI_WAIT_STEP_MS = 100;

/** @brief Промежуток между столбцами таблицы сетей, знакоместа. */
constexpr int WIFI_COLUMN_GAP = 2;

/**
 * @brief Возвращает адрес IPv4 текстом: четыре числа через точку.
 * @param address Адрес.
 * @return Текст.
 */
std::array<char, 16> wifi_address_text(const esp_ip4_addr_t &address)
{
    std::array<char, 16> text{};
    std::snprintf(text.data(), text.size(), IPSTR, IP2STR(&address));
    return text;
}

/**
 * @brief Возвращает, почему подключиться не удалось, — для сообщений.
 *
 * Сначала — ошибка ESP-IDF, потом — код обрыва связи: частые коды —
 * словами, остальные — числом из @c wifi_err_reason_t.
 *
 * @param ff Движок: язык текста.
 * @param status Состояние станции.
 * @return Текст причины.
 */
std::string wifi_failure_text(ff_t *ff, const moka::wifi::station_status &status)
{
    std::array<char, 64> text{};
    if (status.error == ESP_ERR_NO_MEM)
        return FF_TR(ff, FF_TR_EN("not enough memory"), FF_TR_RU("не хватило памяти"));
    if (status.error == ESP_ERR_TIMEOUT)
    {
        std::snprintf(text.data(), text.size(),
                      FF_TR(ff, FF_TR_EN("no success in %d s"), FF_TR_RU("за %d с не вышло")),
                      moka::wifi::station::CONNECT_TIMEOUT_S);
        return text.data();
    }
    if (status.error != ESP_OK)
        return esp_err_to_name(status.error);

    switch (status.reason)
    {
    case WIFI_REASON_NO_AP_FOUND:
    case WIFI_REASON_NO_AP_FOUND_W_COMPATIBLE_SECURITY:
    case WIFI_REASON_NO_AP_FOUND_IN_RSSI_THRESHOLD:
        return FF_TR(ff, FF_TR_EN("network not found"), FF_TR_RU("сеть не найдена"));
    case WIFI_REASON_NO_AP_FOUND_IN_AUTHMODE_THRESHOLD:
        return FF_TR(ff, FF_TR_EN("its security is weaker than WPA2"),
                     FF_TR_RU("её защита слабее WPA2"));
    case WIFI_REASON_AUTH_FAIL:
    case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_MIC_FAILURE:
        return FF_TR(ff, FF_TR_EN("wrong password?"), FF_TR_RU("неверный пароль?"));
    case WIFI_REASON_BEACON_TIMEOUT:
        return FF_TR(ff, FF_TR_EN("the network stopped answering"),
                     FF_TR_RU("сеть перестала отвечать"));
    default:
        break;
    }
    std::snprintf(text.data(), text.size(),
                  FF_TR(ff, FF_TR_EN("reason %u"), FF_TR_RU("причина %u")),
                  static_cast<unsigned>(status.reason));
    return text.data();
}

/**
 * @brief Возвращает строку о состоянии Wi-Fi — для @c .wifi и сообщений
 *        перед приглашением.
 * @param ff Движок: язык текста.
 * @param status Состояние станции.
 * @param signal Сигнал сети, дБм; 0 — не известен.
 * @return Строка без перевода строки.
 */
std::string wifi_status_line(ff_t *ff, const moka::wifi::station_status &status, int signal)
{
    const std::string network = moka::vt::utf8::printable(status.network);
    std::array<char, 192> text{};
    switch (status.state)
    {
    case moka::wifi::station_state::off:
        return FF_TR(ff, FF_TR_EN("Wi-Fi: off."), FF_TR_RU("Wi-Fi: выключен."));
    case moka::wifi::station_state::idle:
        return FF_TR(ff, FF_TR_EN("Wi-Fi: on, not connected."),
                     FF_TR_RU("Wi-Fi: включён, не подключён."));
    case moka::wifi::station_state::connecting:
        std::snprintf(text.data(), text.size(),
                      status.is_reconnecting
                          ? FF_TR(ff, FF_TR_EN("Wi-Fi: connection to %s lost; reconnecting…"),
                                  FF_TR_RU("Wi-Fi: связь с %s пропала, подключение заново…"))
                          : FF_TR(ff, FF_TR_EN("Wi-Fi: connecting to %s…"),
                                  FF_TR_RU("Wi-Fi: подключение к %s…")),
                      network.c_str());
        break;
    case moka::wifi::station_state::connected:
        if (signal != 0)
            std::snprintf(text.data(), text.size(),
                          FF_TR(ff, FF_TR_EN("Wi-Fi: connected to %s, signal %d dBm, address %s."),
                                FF_TR_RU("Wi-Fi: подключён к %s, сигнал %d дБм, адрес %s.")),
                          network.c_str(), signal,
                          moka::shell::p::wifi_address_text(status.address).data());
        else
            std::snprintf(text.data(), text.size(),
                          FF_TR(ff, FF_TR_EN("Wi-Fi: connected to %s, address %s."),
                                FF_TR_RU("Wi-Fi: подключён к %s, адрес %s.")),
                          network.c_str(),
                          moka::shell::p::wifi_address_text(status.address).data());
        break;
    case moka::wifi::station_state::failed:
        std::snprintf(text.data(), text.size(),
                      FF_TR(ff, FF_TR_EN("Wi-Fi: can't connect to %s: %s."),
                            FF_TR_RU("Wi-Fi: не удалось подключиться к %s: %s.")),
                      network.c_str(), moka::shell::p::wifi_failure_text(ff, status).c_str());
        break;
    }
    return text.data();
}

/**
 * @brief Возвращает защиту сети словами — для таблицы @c .wifi.
 * @param ff Движок: язык текста.
 * @param mode Защита.
 * @return Название.
 */
const char *wifi_security_text(ff_t *ff, wifi_auth_mode_t mode)
{
    switch (mode)
    {
    case WIFI_AUTH_OPEN:
        return FF_TR(ff, FF_TR_EN("open"), FF_TR_RU("открытая"));
    case WIFI_AUTH_WEP:
        return "WEP";
    case WIFI_AUTH_WPA_PSK:
        return "WPA";
    case WIFI_AUTH_WPA2_PSK:
        return "WPA2";
    case WIFI_AUTH_WPA_WPA2_PSK:
        return "WPA/WPA2";
    case WIFI_AUTH_ENTERPRISE:
        return "WPA2-EAP";
    case WIFI_AUTH_WPA3_PSK:
        return "WPA3";
    case WIFI_AUTH_WPA2_WPA3_PSK:
        return "WPA2/WPA3";
    case WIFI_AUTH_WAPI_PSK:
        return "WAPI";
    case WIFI_AUTH_OWE:
        return "OWE";
    case WIFI_AUTH_WPA3_ENT_192:
    case WIFI_AUTH_WPA3_ENTERPRISE:
    case WIFI_AUTH_WPA2_WPA3_ENTERPRISE:
    case WIFI_AUTH_WPA_ENTERPRISE:
        return "EAP";
    default:
        break;
    }
    return "?";
}

/**
 * @brief Возвращает имя сети из записи поиска — байты как есть.
 * @param record Запись.
 * @return Имя; пусто, если сеть прячет имя.
 */
std::string_view wifi_record_name(const wifi_ap_record_t &record)
{
    const char *const name = reinterpret_cast<const char *>(record.ssid);
    return std::string_view{name, ::strnlen(name, sizeof(record.ssid))};
}

/**
 * @brief Дописывает к строке таблицы ячейку: текст и пробелы до ширины
 *        столбца и промежутка за ним.
 * @param line Строка таблицы.
 * @param text Текст ячейки в UTF-8.
 * @param width Ширина столбца, знакоместа.
 */
void append_wifi_cell(std::string &line, std::string_view text, int width)
{
    line += text;
    const int padding = width - moka::vt::utf8::length(text) + WIFI_COLUMN_GAP;
    line.append(static_cast<std::size_t>(std::max(padding, 0)), ' ');
}

}


const ff_native_word_t moka::shell::wifi_words::WORDS[] = {
    FF_NATIVE(".wifi", &moka::shell::wifi_words::dot_wifi,
              "( -- )" FF_SEE_ALSO("wifi-connect wifi-disconnect wifi.network") "  "
              FF_TR_EN("List the Wi-Fi networks\n"
                       "Shows the state of Wi-Fi, then searches for networks for about 2 s and "
                       "lists the ones the board hears, the strongest first: the name, the "
                       "signal in dBm (−50 is strong, −80 weak), the channel and the security; "
                       "`*` marks the network the board is connected to. Only 2.4 GHz networks "
                       "show: the ESP32 has no 5 GHz radio. A network that hides its name shows "
                       "as *(hidden)*. *Ctrl+C* or K1 stops the search."),
              FF_TR_RU("Список сетей Wi-Fi\n"
                       "Выводит состояние Wi-Fi, затем около 2 с ищет сети и перечисляет те, "
                       "что слышит плата, от самой громкой: имя, сигнал в дБм (−50 — сильный, "
                       "−80 — слабый), канал и защиту; `*` отмечает сеть, к которой плата "
                       "подключена. Видны только сети 2,4 ГГц: 5 ГГц у ESP32 нет. Сеть, которая "
                       "прячет имя, — *(скрытая)*. *Ctrl+C* или K1 прерывают поиск.")),
    FF_NATIVE("wifi-connect", &moka::shell::wifi_words::wifi_connect,
              "( -- )" FF_SEE_ALSO("wifi-disconnect .wifi wifi.network wifi.password") "  "
              FF_TR_EN("Connect to Wi-Fi\n"
                       "Connects to network *wifi.network* with password *wifi.password* and "
                       "waits for the result: an address, or a failure after 5 attempts or "
                       "30 s. Then the board keeps the connection: if it is lost, the board "
                       "connects again. At start the board connects by itself if *wifi.network* "
                       "isn't empty. *Ctrl+C* or K1 stops the attempt and switches Wi-Fi off."),
              FF_TR_RU("Подключиться к Wi-Fi\n"
                       "Подключается к сети *wifi.network* с паролем *wifi.password* и ждёт "
                       "итога: адреса или неудачи — после 5 попыток или 30 с. Дальше плата "
                       "держит связь: если она пропадёт, плата подключится заново. При запуске "
                       "плата подключается сама, если *wifi.network* не пусто. *Ctrl+C* или K1 "
                       "прерывают попытку и выключают Wi-Fi.")),
    FF_NATIVE("wifi-disconnect", &moka::shell::wifi_words::wifi_disconnect,
              "( -- )" FF_SEE_ALSO("wifi-connect .wifi") "  "
              FF_TR_EN("Disconnect from Wi-Fi\n"
                       "Disconnects from the network and switches the radio off, which gives "
                       "its memory back. The properties stay: at the next start the board "
                       "connects again, unless *wifi.network* is empty."),
              FF_TR_RU("Отключиться от Wi-Fi\n"
                       "Отключается от сети и выключает радио — его память освобождается. "
                       "Свойства остаются: при следующем запуске плата снова подключится, если "
                       "*wifi.network* не пусто.")),
    FF_NATIVE_END,
};


// Открытые

/**
 * @brief Добавляет слова Wi-Fi в словарь движка.
 *
 * Контекст движка (ff_platform_t::context) должен быть оболочкой
 * moka::shell::forth.
 *
 * @param ff Движок.
 * @return @c FF_OK или ошибка ff_register().
 */
ff_error_t moka::shell::wifi_words::register_words(ff_t *ff)
{
    return ff_register(ff, WORDS);
}

/**
 * @brief Сообщает, что стало с подключением, если с прошлого сообщения оно
 *        изменилось: плата подключилась, связь пропала, подключиться не
 *        удалось.
 *
 * Оболочка вызывает метод перед каждым приглашением: подключение при
 * запуске и повторы идут в фоне, а сообщение посреди набираемой строки
 * сбило бы её.
 *
 * @param ff Движок.
 */
void moka::shell::wifi_words::report_change(ff_t *ff)
{
    moka::wifi::station &station = shell(ff).wifi();
    if (!station.take_change())
        return;
    std::string line = moka::shell::p::wifi_status_line(ff, station.status(), station.signal());
    line += '\n';
    shell(ff).write(line);
}


// Закрытые

/**
 * @brief Слово @c .wifi ( -- ): состояние Wi-Fi и сети, которые слышит плата.
 *
 * Сначала — строка о состоянии, потом поиск: если радио выключено, оно
 * включается на время поиска. Пока станция подключается, искать нельзя, и
 * слово говорит об этом. Таблица — подписи столбцов полужирным и по
 * строке на сеть: отметка сети, к которой плата подключена, имя, сигнал,
 * канал и защита. Сети — от самой громкой; из сетей с одним именем —
 * только самая громкая, сети без имени — все. Имена очищены
 * (moka::vt::utf8::printable()): в имени сети могут быть любые байты.
 *
 * @param ff Движок.
 */
void moka::shell::wifi_words::dot_wifi(ff_t *ff)
{
    moka::shell::forth &forth = shell(ff);
    moka::wifi::station &station = forth.wifi();

    // Строка о состоянии — вместо сообщения перед приглашением.
    station.take_change();
    const moka::wifi::station_status status = station.status();
    std::string line = moka::shell::p::wifi_status_line(ff, status, station.signal());
    line += '\n';
    forth.write(line);

    esp_err_t error = station.start_scan();
    if (error == ESP_ERR_WIFI_STATE)
    {
        forth.write(FF_TR(ff,
                          FF_TR_EN("The board is connecting: networks can be listed once it has "
                                   "finished.\n"),
                          FF_TR_RU("Плата подключается: сети можно будет вывести, когда она "
                                   "закончит.\n")));
        return;
    }
    if (error != ESP_OK)
    {
        ff_throwf(ff,
                  error == ESP_ERR_NO_MEM ? moka::shell::p::ALLOCATE_ERROR
                                          : moka::shell::p::NETWORK_ERROR,
                  FF_TR(ff, FF_TR_EN("Can't search for networks: %s."),
                        FF_TR_RU("Не удалось поискать сети: %s.")),
                  esp_err_to_name(error));
        return;
    }
    while (!station.is_scan_done())
    {
        forth.wait(moka::shell::p::WIFI_WAIT_STEP_MS);
        if (forth.is_interrupted())
        {
            station.finish_scan();
            forth.throw_interrupt();
            return;
        }
    }
    moka::external_vector<wifi_ap_record_t> records;
    error = station.scan_results(records);
    station.finish_scan();
    if (error != ESP_OK)
    {
        ff_throwf(ff, moka::shell::p::NETWORK_ERROR,
                  FF_TR(ff, FF_TR_EN("Can't read the networks found: %s."),
                        FF_TR_RU("Не удалось прочитать найденные сети: %s.")),
                  esp_err_to_name(error));
        return;
    }

    std::sort(records.begin(), records.end(),
              [](const wifi_ap_record_t &left, const wifi_ap_record_t &right)
              { return left.rssi > right.rssi; });
    std::vector<std::size_t> shown;
    for (std::size_t index = 0; index < records.size(); ++index)
    {
        const std::string_view name = moka::shell::p::wifi_record_name(records[index]);
        const bool is_repeated =
            !name.empty()
            && std::any_of(shown.begin(), shown.end(),
                           [&records, name](std::size_t other)
                           { return moka::shell::p::wifi_record_name(records[other]) == name; });
        if (!is_repeated)
            shown.push_back(index);
    }
    if (shown.empty())
    {
        forth.write(FF_TR(ff, FF_TR_EN("No networks found.\n"), FF_TR_RU("Сетей не нашлось.\n")));
        return;
    }

    const char *const network_label = FF_TR(ff, FF_TR_EN("Network"), FF_TR_RU("Сеть"));
    const char *const signal_label = FF_TR(ff, FF_TR_EN("Signal, dBm"), FF_TR_RU("Сигнал, дБм"));
    const char *const channel_label = FF_TR(ff, FF_TR_EN("Channel"), FF_TR_RU("Канал"));
    const char *const security_label = FF_TR(ff, FF_TR_EN("Security"), FF_TR_RU("Защита"));
    const char *const hidden_name = FF_TR(ff, FF_TR_EN("(hidden)"), FF_TR_RU("(скрытая)"));

    std::vector<std::string> names;
    names.reserve(shown.size());
    int name_width = moka::vt::utf8::length(network_label);
    for (const std::size_t index : shown)
    {
        const std::string_view name = moka::shell::p::wifi_record_name(records[index]);
        names.push_back(name.empty() ? std::string{hidden_name} : moka::vt::utf8::printable(name));
        name_width = std::max(name_width, moka::vt::utf8::length(names.back()));
    }
    const int signal_width = moka::vt::utf8::length(signal_label);
    const int channel_width = moka::vt::utf8::length(channel_label);

    std::string header{"  "};
    moka::shell::p::append_wifi_cell(header, network_label, name_width);
    moka::shell::p::append_wifi_cell(header, signal_label, signal_width);
    moka::shell::p::append_wifi_cell(header, channel_label, channel_width);
    header += security_label;
    std::array<char, moka::vt::style::SGR_SIZE> sgr{};
    const std::string_view restore = forth.terminal().current_style().sgr(sgr);
    forth.write("\x1b[1m");
    forth.write(header);
    forth.write(restore);
    forth.write("\n");

    const bool is_connected = status.state == moka::wifi::station_state::connected;
    for (std::size_t row = 0; row < shown.size(); ++row)
    {
        const wifi_ap_record_t &record = records[shown[row]];
        const bool is_current =
            is_connected && moka::shell::p::wifi_record_name(record) == status.network;
        std::array<char, 8> signal{};
        std::snprintf(signal.data(), signal.size(), "%d", record.rssi);
        std::array<char, 8> channel{};
        std::snprintf(channel.data(), channel.size(), "%u", static_cast<unsigned>(record.primary));

        line.assign(is_current ? "* " : "  ");
        moka::shell::p::append_wifi_cell(line, names[row], name_width);
        moka::shell::p::append_wifi_cell(line, signal.data(), signal_width);
        moka::shell::p::append_wifi_cell(line, channel.data(), channel_width);
        line += moka::shell::p::wifi_security_text(ff, record.authmode);
        line += '\n';
        forth.write(line);
    }
}

/**
 * @brief Слово @c wifi-connect ( -- ): подключается к сети из свойств и ждёт
 *        итога.
 *
 * Без имени сети — ошибка. Иначе слово пишет, к какой сети подключается,
 * и ждёт, пока станция подключится или сдастся (moka::wifi::station):
 * подключившись, пишет адрес, а неудачу бросает исключением с причиной.
 * Прерывание (Ctrl+C, K1) отменяет подключение и выключает радио.
 *
 * @param ff Движок.
 */
void moka::shell::wifi_words::wifi_connect(ff_t *ff)
{
    moka::shell::forth &forth = shell(ff);
    moka::wifi::station &station = forth.wifi();
    const std::string &network = moka::shell::properties::wifi_network.value();
    if (network.empty())
    {
        ff_throwf(ff, moka::shell::p::NETWORK_ERROR, "%s",
                  FF_TR(ff,
                        FF_TR_EN("No network to connect to: set one with \"name\" wifi.network "
                                 "pr!."),
                        FF_TR_RU("Сеть не задана: задайте её — \"имя\" wifi.network pr!.")));
        return;
    }

    const esp_err_t error =
        station.connect(network, moka::shell::properties::wifi_password.value());
    if (error == ESP_OK)
    {
        std::string line = moka::shell::p::wifi_status_line(ff, station.status(), 0);
        line += '\n';
        forth.write(line);
        while (station.status().state == moka::wifi::station_state::connecting)
        {
            forth.wait(moka::shell::p::WIFI_WAIT_STEP_MS);
            if (forth.is_interrupted())
            {
                station.disconnect();
                forth.throw_interrupt();
                return;
            }
        }
    }

    station.take_change();
    const moka::wifi::station_status status = station.status();
    if (status.state == moka::wifi::station_state::connected)
    {
        std::string line = moka::shell::p::wifi_status_line(ff, status, station.signal());
        line += '\n';
        forth.write(line);
        return;
    }
    ff_throwf(ff,
              status.error == ESP_ERR_NO_MEM ? moka::shell::p::ALLOCATE_ERROR
                                             : moka::shell::p::NETWORK_ERROR,
              FF_TR(ff, FF_TR_EN("Can't connect to %s: %s."),
                    FF_TR_RU("Не удалось подключиться к %s: %s.")),
              moka::vt::utf8::printable(status.network).c_str(),
              moka::shell::p::wifi_failure_text(ff, status).c_str());
}

/**
 * @brief Слово @c wifi-disconnect ( -- ): отключается от сети и выключает
 *        радио.
 * @param ff Движок.
 */
void moka::shell::wifi_words::wifi_disconnect(ff_t *ff)
{
    moka::wifi::station &station = shell(ff).wifi();
    station.disconnect();
    station.take_change();
    std::string line = moka::shell::p::wifi_status_line(ff, station.status(), 0);
    line += '\n';
    shell(ff).write(line);
}

/**
 * @brief Возвращает оболочку — контекст движка.
 * @param ff Движок.
 * @return Оболочка.
 */
moka::shell::forth &moka::shell::wifi_words::shell(ff_t *ff)
{
    return *static_cast<moka::shell::forth *>(ff_context(ff));
}
