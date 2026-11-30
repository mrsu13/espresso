#pragma once

#include "moka_ps2_virtual_key.h"

#include <cstdint>


namespace moka::vt
{

class layout_switch
{

public:

    bool feed(moka::ps2::virtual_key vk, bool is_down);

private:

    /**
     * @brief Нажатые клавиши-модификаторы — Ctrl, Shift, Alt и GUI, левые и
     *        правые, — по разряду на клавишу.
     */
    std::uint8_t _modifiers = 0;

    /**
     * @brief Нажаты ли Ctrl и Shift без других клавиш: тогда отпускание
     *        одной из них переключит раскладку.
     */
    bool _is_armed = false;
};

}
