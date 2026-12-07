#pragma once

#include "moka_wifi_station_state.h"

#include <esp_err.h>
#include <esp_netif_ip_addr.h>

#include <cstdint>
#include <string>


/**
 * @file
 * @brief Снимок состояния станции Wi-Fi moka::wifi::station_status.
 */


namespace moka::wifi
{

/**
 * @brief Снимок состояния станции Wi-Fi: что она делает, с какой сетью и
 *        что случилось (moka::wifi::station::status()).
 */
struct station_status
{
    /** @brief Что делает станция. */
    moka::wifi::station_state state = moka::wifi::station_state::off;

    /** @brief Сеть, к которой плата подключена или подключается; пусто, если такой нет. */
    std::string network;

    /** @brief Адрес платы в сети; нули, пока адреса нет. */
    esp_ip4_addr_t address = {};

    /** @brief Подключается ли плата заново, потому что связь пропала. */
    bool is_reconnecting = false;

    /**
     * @brief Почему связь оборвалась в последний раз — код @c wifi_err_reason_t;
     *        0 — не обрывалась.
     */
    std::uint8_t reason = 0;

    /**
     * @brief Ошибка ESP-IDF, из-за которой подключиться не удалось, — не
     *        хватило памяти, вышло время; @c ESP_OK — такой не было.
     */
    esp_err_t error = ESP_OK;
};

}
