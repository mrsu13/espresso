#pragma once

#include "moka_property.h"

#include <string>


namespace moka::shell
{

class properties
{

public:

    properties() = delete;

    /**
     * @brief Видеорежим терминала: с ним плата запускается, а новое
     *        значение сразу включает его (свойство @c video.mode).
     */
    static moka::property<int> video_mode;

    /**
     * @brief Язык текстов оболочки — сообщений, справки, подсказок: с ним
     *        оболочка запускается, а новое значение сразу переключает его
     *        (свойство @c language).
     */
    static moka::property<std::string> language;

    /**
     * @brief Сеть Wi-Fi, к которой подключается плата: при запуске, если
     *        имя не пустое, и словом @c wifi-connect (свойство @c wifi.network).
     */
    static moka::property<std::string> wifi_network;

    /** @brief Пароль сети Wi-Fi, открытым текстом (свойство @c wifi.password). */
    static moka::property<std::string> wifi_password;
};

}
