#pragma once

#include "moka_non_copyable.h"

#include <esp_err.h>
#include <esp_http_client.h>

#include <cstdint>
#include <span>
#include <string>
#include <string_view>


namespace moka::net
{

class http_download : moka::non_copyable
{

public:

    explicit http_download(std::string_view url);
    ~http_download();

    esp_err_t open();
    int read(std::span<std::uint8_t> data);
    bool is_complete();
    void close();

    inline int status() const;
    inline std::int64_t size() const;

private:

    /** @brief Сколько ждать сеть — соединения и каждого куска ответа, мс. */
    static constexpr int TIMEOUT_MS = 10000;

    /** @brief Буфер приёма клиента HTTP, байты: из него клиент разбирает ответ. */
    static constexpr int BUFFER_SIZE = 1024;

    /** @brief Адрес. */
    std::string _url;

    /** @brief Клиент HTTP ESP-IDF; @c nullptr, пока запрос не открыт. */
    esp_http_client_handle_t _client;

    /** @brief Код ответа HTTP; 0, пока ответа нет. */
    int _status;

    /** @brief Размер тела ответа, байты; -1 — не известен (ответ по кускам). */
    std::int64_t _size;
};

}


// Реализация

// Открытые

/**
 * @brief Возвращает код ответа HTTP, когда open() его получил.
 * @return Код: 200 — данные идут; 0 — ответа нет.
 */
int moka::net::http_download::status() const
{
    return _status;
}

/**
 * @brief Возвращает размер тела ответа из заголовка Content-Length.
 * @return Байты; -1, если сервер его не сказал — шлёт ответ по кускам.
 */
std::int64_t moka::net::http_download::size() const
{
    return _size;
}
