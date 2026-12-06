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
};

}
