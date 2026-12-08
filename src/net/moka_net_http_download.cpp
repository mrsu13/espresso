/**
 * @file moka_net_http_download.h
 * @brief Объявление загрузки по HTTP moka::net::http_download.
 */

/**
 * @file moka_net_http_download.cpp
 * @brief Загрузка по HTTP: запрос GET и чтение ответа кусками.
 */

#include "moka_net_http_download.h"

#include <algorithm>
#include <climits>


/**
 * @class moka::net::http_download
 * @brief Загрузка по HTTP: запрос GET и тело ответа кусками — для
 *        обновления прошивки по сети (раздел 7.9 документа об устройстве).
 *
 * open() соединяется с сервером, шлёт запрос и читает заголовки ответа;
 * затем read() отдаёт тело ответа кусками, какие пришли, а is_complete()
 * говорит, всё ли оно пришло. Сеть нужна любая — сейчас это Wi-Fi.
 * Только HTTP: TLS в сборке нет (CONFIG_ESP_HTTP_CLIENT_ENABLE_HTTPS) —
 * подлинность образа прошивки проверяет его подпись. Перенаправления
 * (коды 3xx) не выполняются: нужен адрес самого файла.
 *
 * Клиент HTTP ESP-IDF берёт буфер приёма во внутренней ОЗУ, а буферы
 * сокета — в PSRAM, как все буферы сети (раздел 7.10).
 */


// Открытые

/**
 * @brief Создаёт загрузку; соединяется open().
 * @param url Адрес: @c http://сервер[:порт]/путь.
 */
moka::net::http_download::http_download(std::string_view url)
    : _url{url}
    , _client{nullptr}
    , _status{0}
    , _size{-1}
{
}

/**
 * @brief Закрывает соединение, если оно открыто.
 */
moka::net::http_download::~http_download()
{
    close();
}

/**
 * @brief Соединяется с сервером, шлёт запрос GET и читает заголовки ответа.
 * @return @c ESP_OK, если сервер ответил 200 и тело ответа можно читать;
 *         @c ESP_ERR_INVALID_RESPONSE, если он ответил другим кодом
 *         (status()); @c ESP_ERR_INVALID_ARG, если адрес не разобрать или не
 *         хватило памяти на клиента; @c ESP_ERR_TIMEOUT, если ответа нет за
 *         @c TIMEOUT_MS; другая ошибка клиента HTTP — например,
 *         @c ESP_ERR_HTTP_CONNECT, если не удалось соединиться.
 */
esp_err_t moka::net::http_download::open()
{
    close();
    esp_http_client_config_t config{};
    config.url = _url.c_str();
    config.timeout_ms = TIMEOUT_MS;
    config.buffer_size = BUFFER_SIZE;
    _client = esp_http_client_init(&config);
    if (!_client)
        return ESP_ERR_INVALID_ARG;

    const esp_err_t error = esp_http_client_open(_client, 0);
    if (error != ESP_OK)
        return error;
    const std::int64_t length = esp_http_client_fetch_headers(_client);
    if (length < 0)
        return length == -ESP_ERR_HTTP_EAGAIN ? ESP_ERR_TIMEOUT : ESP_FAIL;
    _status = esp_http_client_get_status_code(_client);
    if (_status != 200)
        return ESP_ERR_INVALID_RESPONSE;
    // Без Content-Length — и у ответа по кускам — размер не известен.
    _size = esp_http_client_is_chunked_response(_client) || length == 0 ? -1 : length;
    return ESP_OK;
}

/**
 * @brief Читает следующий кусок тела ответа: сколько пришло, не больше
 *        @p data.
 * @param data Куда читать.
 * @return Сколько байтов прочитано; 0 — тело кончилось или соединение
 *         закрыто (is_complete() скажет, всё ли пришло); меньше нуля —
 *         ошибка, @c -ESP_ERR_HTTP_EAGAIN — за @c TIMEOUT_MS ничего не
 *         пришло.
 */
int moka::net::http_download::read(std::span<std::uint8_t> data)
{
    if (!_client)
        return -1;
    return esp_http_client_read(_client, reinterpret_cast<char *>(data.data()),
                                static_cast<int>(std::min<std::size_t>(data.size(), INT_MAX)));
}

/**
 * @brief Сообщает, пришло ли тело ответа целиком.
 * @return @c true, если клиент HTTP получил всё тело.
 */
bool moka::net::http_download::is_complete()
{
    return _client && esp_http_client_is_complete_data_received(_client);
}

/**
 * @brief Закрывает соединение и освобождает клиента HTTP.
 */
void moka::net::http_download::close()
{
    if (!_client)
        return;
    esp_http_client_close(_client);
    esp_http_client_cleanup(_client);
    _client = nullptr;
}
