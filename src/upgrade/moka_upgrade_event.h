#pragma once

#include "moka_firmware_install_result.h"
#include "moka_upgrade_event_type.h"

#include <esp_err.h>

#include <string>


namespace moka::upgrade
{

/**
 * @brief Итог фоновой проверки обновлений, о котором оболочка сообщает
 *        перед приглашением (moka::upgrade::service::take_event()).
 *
 * Текст сообщения пишет оболочка — на своём языке, — а здесь только то,
 * что случилось.
 */
struct event
{
    /** @brief Что случилось. */
    moka::upgrade::event_type type = moka::upgrade::event_type::available;

    /** @brief Версия найденной прошивки — в том виде, в каком она в образе. */
    std::string version;

    /** @brief У @c failed — что не удалось. */
    moka::firmware::install_result result = moka::firmware::install_result::done;

    /**
     * @brief У @c failed — ошибка ESP-IDF шага, который не удался; у ошибки
     *        загрузки — @c ESP_ERR_TIMEOUT (данные не шли) или @c ESP_FAIL
     *        (соединение оборвалось).
     */
    esp_err_t error = ESP_OK;
};

}
