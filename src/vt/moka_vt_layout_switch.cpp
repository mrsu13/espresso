/**
 * @file moka_vt_layout_switch.h
 * @brief Объявление переключателя раскладки moka::vt::layout_switch.
 */

/**
 * @file moka_vt_layout_switch.cpp
 * @brief Переключатель раскладки клавиатуры PS/2: сочетание Ctrl+Shift.
 */

#include "moka_vt_layout_switch.h"


/**
 * @class moka::vt::layout_switch
 * @brief Узнаёт в нажатиях клавиш PS/2 переключение раскладки — Ctrl+Shift.
 *
 * Раскладка переключается, когда отпускают Ctrl или Shift, если их нажали
 * вместе и с тех пор не нажимали других клавиш, а Alt и GUI при этом не
 * нажаты. Так Ctrl+Shift+End, Ctrl+Shift+стрелка и другие сочетания с
 * Ctrl+Shift раскладку не трогают. Ctrl и Shift — любые, левые и правые.
 * Отпускание клавиши, нажатой ещё до Ctrl+Shift, переключению не мешает:
 * она не нажата после них.
 *
 * Переключателю нужны все нажатия и отпускания клавиш по порядку: его
 * зовёт задача клавиатуры PS/2 из обработчика
 * moka::ps2::keyboard::on_virtual_key (moka::vt::terminal::begin()).
 */


namespace moka::vt::p
{

/** @brief Разряды левого и правого Ctrl в moka::vt::layout_switch::_modifiers. */
constexpr std::uint8_t CTRL_KEYS = 0x03;

/** @brief Разряды левого и правого Shift. */
constexpr std::uint8_t SHIFT_KEYS = 0x0C;

/** @brief Разряды левых и правых Alt и GUI: с ними Ctrl+Shift — уже не переключение. */
constexpr std::uint8_t OTHER_MODIFIERS = 0xF0;

/**
 * @brief Возвращает разряд клавиши-модификатора.
 * @param vk Виртуальная клавиша.
 * @return Разряд в moka::vt::layout_switch::_modifiers или 0, если это не
 *         Ctrl, Shift, Alt и не GUI.
 */
constexpr std::uint8_t modifier_bit(moka::ps2::virtual_key vk)
{
    switch (vk)
    {
        case moka::ps2::virtual_key::vk_lctrl:
            return 0x01;
        case moka::ps2::virtual_key::vk_rctrl:
            return 0x02;
        case moka::ps2::virtual_key::vk_lshift:
            return 0x04;
        case moka::ps2::virtual_key::vk_rshift:
            return 0x08;
        case moka::ps2::virtual_key::vk_lalt:
            return 0x10;
        case moka::ps2::virtual_key::vk_ralt:
            return 0x20;
        case moka::ps2::virtual_key::vk_lgui:
            return 0x40;
        case moka::ps2::virtual_key::vk_rgui:
            return 0x80;
        default:
            return 0;
    }
}

}


// Открытые

/**
 * @brief Принимает нажатие или отпускание клавиши.
 *
 * Клавиатура повторяет нажатие клавиши, которую держат; повторы Ctrl и
 * Shift — такие же нажатия, они переключению не мешают.
 *
 * @param vk Виртуальная клавиша.
 * @param is_down @c true — клавишу нажали, @c false — отпустили.
 * @return @c true, если это отпускание переключает раскладку.
 */
bool moka::vt::layout_switch::feed(moka::ps2::virtual_key vk, bool is_down)
{
    const std::uint8_t bit = moka::vt::p::modifier_bit(vk);
    if (bit == 0)
    {
        // Другая клавиша после Ctrl+Shift — это сочетание с ними, а не переключение.
        if (is_down)
            _is_armed = false;
        return false;
    }

    if (is_down)
    {
        _modifiers |= bit;
        _is_armed = (_modifiers & moka::vt::p::CTRL_KEYS) != 0
            && (_modifiers & moka::vt::p::SHIFT_KEYS) != 0
            && (_modifiers & moka::vt::p::OTHER_MODIFIERS) == 0;
        return false;
    }

    _modifiers &= static_cast<std::uint8_t>(~bit);
    const bool is_switch =
        _is_armed && (bit & (moka::vt::p::CTRL_KEYS | moka::vt::p::SHIFT_KEYS)) != 0;
    _is_armed = false;
    return is_switch;
}
