#pragma once

#include "moka_property.h"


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
};

}
