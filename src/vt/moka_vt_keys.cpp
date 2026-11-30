/**
 * @file moka_vt_keys.h
 * @brief Объявление перевода нажатий клавиш PS/2 в байты VT220, moka::vt::key_sequence().
 */

/**
 * @file moka_vt_keys.cpp
 * @brief Перевод нажатий клавиш PS/2 в байты, которые шлёт терминал VT220 или xterm.
 */

#include "moka_vt_keys.h"

#include "moka_vt_controls.h"
#include "moka_vt_utf8.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>


namespace moka::vt::p
{

/**
 * @brief Как особая клавиша записывается в последовательности VT220 и xterm.
 */
struct special_key
{
    /** @brief Виртуальная клавиша. */
    moka::ps2::virtual_key vk = moka::ps2::virtual_key::vk_none;

    /** @brief Последний байт: буква (@c A — стрелка вверх, @c P — F1) или @c ~ у клавиш с номером. */
    char final_byte = 0;

    /** @brief Номер клавиши в @c ESC @c [номер~; 0 — у клавиш с буквой. */
    int number = 0;

    /** @brief Без признаков записывается как @c ESC @c O буква (F1–F4), а не @c ESC @c [ буква. */
    bool is_ss3 = false;
};

/**
 * @brief Особые клавиши и их последовательности.
 *
 * Клавиши дополнительной клавиатуры с выключенным NUM LOCK шлют то же, что
 * их двойники; с включённым у них есть знак ASCII, и до этой таблицы дело
 * не доходит.
 */
constexpr special_key SPECIAL_KEYS[] = {
    {moka::ps2::virtual_key::vk_up, 'A', 0, false},
    {moka::ps2::virtual_key::vk_kp_up, 'A', 0, false},
    {moka::ps2::virtual_key::vk_down, 'B', 0, false},
    {moka::ps2::virtual_key::vk_kp_down, 'B', 0, false},
    {moka::ps2::virtual_key::vk_right, 'C', 0, false},
    {moka::ps2::virtual_key::vk_kp_right, 'C', 0, false},
    {moka::ps2::virtual_key::vk_left, 'D', 0, false},
    {moka::ps2::virtual_key::vk_kp_left, 'D', 0, false},
    {moka::ps2::virtual_key::vk_home, 'H', 0, false},
    {moka::ps2::virtual_key::vk_kp_home, 'H', 0, false},
    {moka::ps2::virtual_key::vk_end, 'F', 0, false},
    {moka::ps2::virtual_key::vk_kp_end, 'F', 0, false},
    {moka::ps2::virtual_key::vk_insert, '~', 2, false},
    {moka::ps2::virtual_key::vk_kp_insert, '~', 2, false},
    {moka::ps2::virtual_key::vk_delete, '~', 3, false},
    {moka::ps2::virtual_key::vk_kp_delete, '~', 3, false},
    {moka::ps2::virtual_key::vk_pageup, '~', 5, false},
    {moka::ps2::virtual_key::vk_kp_pageup, '~', 5, false},
    {moka::ps2::virtual_key::vk_pagedown, '~', 6, false},
    {moka::ps2::virtual_key::vk_kp_pagedown, '~', 6, false},
    {moka::ps2::virtual_key::vk_f1, 'P', 0, true},
    {moka::ps2::virtual_key::vk_f2, 'Q', 0, true},
    {moka::ps2::virtual_key::vk_f3, 'R', 0, true},
    {moka::ps2::virtual_key::vk_f4, 'S', 0, true},
    {moka::ps2::virtual_key::vk_f5, '~', 15, false},
    {moka::ps2::virtual_key::vk_f6, '~', 17, false},
    {moka::ps2::virtual_key::vk_f7, '~', 18, false},
    {moka::ps2::virtual_key::vk_f8, '~', 19, false},
    {moka::ps2::virtual_key::vk_f9, '~', 20, false},
    {moka::ps2::virtual_key::vk_f10, '~', 21, false},
    {moka::ps2::virtual_key::vk_f11, '~', 23, false},
    {moka::ps2::virtual_key::vk_f12, '~', 24, false},
};

/**
 * @brief Клавиша русской раскладки: где она и что даёт без Shift и с Shift.
 */
struct russian_key
{
    /** @brief Скан-код клавиши в наборе 2, в котором работает клавиатура (moka::ps2::keyboard). */
    std::uint8_t scancode = 0;

    /** @brief Знак без Shift. */
    char32_t lower = 0;

    /** @brief Знак с Shift. */
    char32_t upper = 0;

    /** @brief Буква ли это: у букв CAPS LOCK меняет строчную на заглавную и обратно. */
    bool is_letter = false;
};

/**
 * @brief Русская раскладка ЙЦУКЕН — как в Windows.
 *
 * Здесь только клавиши, у которых знаки не те, что в раскладке US: у
 * остальных — цифр 1, 5, 8, 9, 0, клавиш «-» и «=» — знаки и в ней те же,
 * и их даёт драйвер клавиатуры. Скан-коды особых клавиш начинаются с 0xE0,
 * а клавиши цифровой панели — свои, поэтому их в таблице нет: они в обеих
 * раскладках одни.
 */
constexpr russian_key RUSSIAN_KEYS[] = {
    // Ряд цифр: клавиши «`», 2, 3, 4, 6 и 7.
    {0x0E, U'ё', U'Ё', true},
    {0x1E, U'2', U'"', false},
    {0x26, U'3', U'№', false},
    {0x25, U'4', U';', false},
    {0x36, U'6', U':', false},
    {0x3D, U'7', U'?', false},
    // Ряд Q … ] и клавиша «\».
    {0x15, U'й', U'Й', true},
    {0x1D, U'ц', U'Ц', true},
    {0x24, U'у', U'У', true},
    {0x2D, U'к', U'К', true},
    {0x2C, U'е', U'Е', true},
    {0x35, U'н', U'Н', true},
    {0x3C, U'г', U'Г', true},
    {0x43, U'ш', U'Ш', true},
    {0x44, U'щ', U'Щ', true},
    {0x4D, U'з', U'З', true},
    {0x54, U'х', U'Х', true},
    {0x5B, U'ъ', U'Ъ', true},
    {0x5D, U'\\', U'/', false},
    // Ряд A … '.
    {0x1C, U'ф', U'Ф', true},
    {0x1B, U'ы', U'Ы', true},
    {0x23, U'в', U'В', true},
    {0x2B, U'а', U'А', true},
    {0x34, U'п', U'П', true},
    {0x33, U'р', U'Р', true},
    {0x3B, U'о', U'О', true},
    {0x42, U'л', U'Л', true},
    {0x4B, U'д', U'Д', true},
    {0x4C, U'ж', U'Ж', true},
    {0x52, U'э', U'Э', true},
    // Ряд Z … /.
    {0x1A, U'я', U'Я', true},
    {0x22, U'ч', U'Ч', true},
    {0x21, U'с', U'С', true},
    {0x2A, U'м', U'М', true},
    {0x32, U'и', U'И', true},
    {0x31, U'т', U'Т', true},
    {0x3A, U'ь', U'Ь', true},
    {0x41, U'б', U'Б', true},
    {0x49, U'ю', U'Ю', true},
    {0x4A, U'.', U',', false},
};

/**
 * @brief Переводит нажатие клавиши в знак русской раскладки.
 * @param item Нажатие клавиши без Ctrl и Alt.
 * @param bytes Куда записать байты знака UTF-8.
 * @return Число записанных байтов, 0 — у клавиши в русской раскладке
 *         знаки те же, что в US.
 */
int russian_character(const moka::ps2::virtual_key_item &item,
                      std::array<char, moka::vt::MAX_KEY_SEQUENCE> &bytes)
{
    for (const russian_key &key : RUSSIAN_KEYS)
    {
        if (key.scancode != item.scancode[0])
            continue;
        const bool is_upper = key.is_letter ? item.shift != item.capslock : item.shift != 0;
        std::array<char, moka::vt::utf8::MAX_BYTES> character{};
        const int length = moka::vt::utf8::encode(is_upper ? key.upper : key.lower, character);
        std::copy_n(character.data(), length, bytes.data());
        return length;
    }
    return 0;
}

}


// Открытые

/**
 * @brief Переводит нажатие клавиши PS/2 в байты, которые шлёт терминал VT220 или xterm.
 *
 * Отпускание клавиши и клавиши без знака (Shift, NUM LOCK) байтов не дают.
 * Особые клавиши — стрелки, Home, End, Insert, Delete, PgUp, PgDn, F1–F12 —
 * дают последовательности: стрелка вверх — @c ESC @c [A, Delete —
 * @c ESC @c [3~, F1 — @c ESC @c OP. С Shift, Alt или Ctrl в них появляется
 * второй параметр: 1 плюс признаки (Shift — 1, Alt — 2, Ctrl — 4), так что
 * Ctrl+← — @c ESC @c [1;5D. Shift+Tab — @c ESC @c [Z. Backspace даёт DEL
 * (0x7F), Ctrl+Backspace — BS (0x08). Остальные клавиши дают свой знак
 * ASCII — драйвер клавиатуры уже учёл раскладку US, Shift и Ctrl (Ctrl+A
 * — 0x01), — а с Alt перед знаком идёт ESC.
 *
 * Включённый SCROLL LOCK — русская раскладка ЙЦУКЕН, как в Windows
 * (раздел 6.3 документа об устройстве): клавиши букв и знаков дают
 * кириллицу и знаки этой раскладки в UTF-8 — Shift+3 — №, клавиша «/» —
 * точку; у букв CAPS LOCK меняет строчную на заглавную. С Ctrl и Alt
 * клавиши — как в раскладке US: Ctrl+Ы — Ctrl+S, Alt+Я — ESC и z. Сама
 * клавиша SCROLL LOCK байтов не даёт, хотя драйвер даёт ей знак XON или
 * XOFF: она переключает раскладку.
 *
 * @param item Событие клавиатуры.
 * @param bytes Куда записать байты.
 * @return Число записанных байтов, 0 — клавиша ничего не шлёт.
 */
int moka::vt::key_sequence(const moka::ps2::virtual_key_item &item,
                           std::array<char, moka::vt::MAX_KEY_SEQUENCE> &bytes)
{
    if (!item.down || item.vk == moka::ps2::virtual_key::vk_scrolllock)
        return 0;

    const bool is_alt = item.lalt || item.ralt;
    const int modifiers = 1 + (item.shift ? 1 : 0) + (is_alt ? 2 : 0) + (item.ctrl ? 4 : 0);

    for (const moka::vt::p::special_key &key : moka::vt::p::SPECIAL_KEYS)
    {
        if (key.vk != item.vk)
            continue;

        int length = 0;
        if (key.final_byte == '~')
            length = modifiers > 1
                ? std::snprintf(bytes.data(), bytes.size(), "\x1b[%d;%d~", key.number, modifiers)
                : std::snprintf(bytes.data(), bytes.size(), "\x1b[%d~", key.number);
        else if (modifiers > 1)
            length =
                std::snprintf(bytes.data(), bytes.size(), "\x1b[1;%d%c", modifiers, key.final_byte);
        else
            length = std::snprintf(bytes.data(), bytes.size(), "\x1b%c%c", key.is_ss3 ? 'O' : '[',
                                   key.final_byte);
        return length;
    }

    if (item.vk == moka::ps2::virtual_key::vk_tab && item.shift)
        return std::snprintf(bytes.data(), bytes.size(), "\x1b[Z");

    if (item.scrolllock && !item.ctrl && !is_alt)
    {
        const int length = moka::vt::p::russian_character(item, bytes);
        if (length > 0)
            return length;
    }

    int length = 0;
    if (is_alt)
        bytes[static_cast<std::size_t>(length++)] = static_cast<char>(moka::vt::ESC);

    if (item.vk == moka::ps2::virtual_key::vk_backspace)
        bytes[static_cast<std::size_t>(length++)] =
            static_cast<char>(item.ctrl ? moka::vt::BS : moka::vt::DEL);
    else if (item.ascii < 0x80)
        bytes[static_cast<std::size_t>(length++)] = static_cast<char>(item.ascii);
    else
        return 0;
    return length;
}
