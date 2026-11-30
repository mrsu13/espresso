/**
 * @file moka_vt_keys_test.cpp
 * @brief Проверки перевода клавиш PS/2 в байты VT220, moka::vt::key_sequence().
 */

#include "moka_vt_tests.h"

#include "moka_ps2_virtual_key.h"
#include "moka_ps2_virtual_key_item.h"
#include "moka_vt_keys.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>


namespace moka::vt::test::p
{

/** @brief Признаки клавиатуры, нажатые вместе с клавишей. */
enum class with
{
    /** @brief Без признаков. */
    nothing,

    /** @brief Shift. */
    shift,

    /** @brief Alt. */
    alt,

    /** @brief Ctrl. */
    ctrl,

    /** @brief Ctrl и Shift. */
    ctrl_shift,

    /** @brief Без признаков, но с включённым CAPS LOCK. */
    caps_lock,

    /** @brief Shift с включённым CAPS LOCK. */
    shift_caps_lock,
};

/**
 * @brief Собирает событие клавиатуры, какое дал бы драйвер.
 * @param vk Виртуальная клавиша.
 * @param ascii Знак, который драйвер клавиатуры дал бы этой клавише; 0xFF — нет знака.
 * @param modifiers Нажатые вместе с ней признаки.
 * @param is_down @c true — нажатие, @c false — отпускание.
 * @return Событие.
 */
moka::ps2::virtual_key_item event(moka::ps2::virtual_key vk, int ascii,
                                  moka::vt::test::p::with modifiers, bool is_down)
{
    moka::ps2::virtual_key_item item{};
    item.vk = vk;
    item.down = is_down ? 1 : 0;
    item.ascii = static_cast<std::uint8_t>(ascii);
    item.shift = modifiers == moka::vt::test::p::with::shift
        || modifiers == moka::vt::test::p::with::ctrl_shift
        || modifiers == moka::vt::test::p::with::shift_caps_lock;
    item.lalt = modifiers == moka::vt::test::p::with::alt;
    item.ctrl = modifiers == moka::vt::test::p::with::ctrl
        || modifiers == moka::vt::test::p::with::ctrl_shift;
    item.capslock = modifiers == moka::vt::test::p::with::caps_lock
        || modifiers == moka::vt::test::p::with::shift_caps_lock;
    return item;
}

/**
 * @brief Возвращает байты, которые даёт событие клавиатуры.
 * @param item Событие.
 * @return Байты последовательности.
 */
std::string bytes_of(const moka::ps2::virtual_key_item &item)
{
    std::array<char, moka::vt::MAX_KEY_SEQUENCE> bytes{};
    const int length = moka::vt::key_sequence(item, bytes);
    return std::string(bytes.data(), static_cast<std::size_t>(length));
}

/**
 * @brief Возвращает байты, которые даёт нажатие клавиши в раскладке US.
 * @param vk Виртуальная клавиша.
 * @param ascii Знак, который драйвер клавиатуры дал бы этой клавише; 0xFF — нет знака.
 * @param modifiers Нажатые вместе с ней признаки.
 * @param is_down @c true — нажатие, @c false — отпускание.
 * @return Байты последовательности.
 */
std::string sequence(moka::ps2::virtual_key vk, int ascii,
                     moka::vt::test::p::with modifiers = moka::vt::test::p::with::nothing,
                     bool is_down = true)
{
    return moka::vt::test::p::bytes_of(moka::vt::test::p::event(vk, ascii, modifiers, is_down));
}

/**
 * @brief Возвращает байты, которые даёт нажатие клавиши в русской раскладке — с SCROLL LOCK.
 * @param scancode Скан-код клавиши в наборе 2; у особых клавиш — префикс 0xE0.
 * @param vk Виртуальная клавиша, которую драйвер даёт в раскладке US.
 * @param ascii Знак, который драйвер дал бы этой клавише; 0xFF — нет знака.
 * @param modifiers Нажатые вместе с ней признаки.
 * @return Байты последовательности.
 */
std::string russian(std::uint8_t scancode, moka::ps2::virtual_key vk, int ascii,
                    moka::vt::test::p::with modifiers = moka::vt::test::p::with::nothing)
{
    moka::ps2::virtual_key_item item = moka::vt::test::p::event(vk, ascii, modifiers, true);
    item.scancode[0] = scancode;
    item.scrolllock = 1;
    return moka::vt::test::p::bytes_of(item);
}

}


// Открытые

void moka::vt::test::keys_tests(moka::test::context &context)
{
    constexpr int NO_ASCII = 0xFF;

    context.set_case("keys: characters");
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::sequence(moka::ps2::virtual_key::vk_a, 'a'), "a");
    MOKA_CHECK_EQUAL(context,
                     moka::vt::test::p::sequence(moka::ps2::virtual_key::vk_a, 'a',
                                                 moka::vt::test::p::with::alt),
                     moka::vt::test::caret("^[a"));
    MOKA_CHECK_EQUAL(context,
                     moka::vt::test::p::sequence(moka::ps2::virtual_key::vk_a, 0x01,
                                                 moka::vt::test::p::with::ctrl),
                     "\x01");
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::sequence(moka::ps2::virtual_key::vk_return, '\r'),
                     "\r");
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::sequence(moka::ps2::virtual_key::vk_escape, 0x1B),
                     moka::vt::test::caret("^["));
    MOKA_CHECK_EQUAL(context,
                     moka::vt::test::p::sequence(moka::ps2::virtual_key::vk_space, 0x00,
                                                 moka::vt::test::p::with::ctrl),
                     std::string(1, '\0'));

    context.set_case("keys: backspace and tab");
    MOKA_CHECK_EQUAL(
        context, moka::vt::test::p::sequence(moka::ps2::virtual_key::vk_backspace, 0x08), "\x7f");
    MOKA_CHECK_EQUAL(context,
                     moka::vt::test::p::sequence(moka::ps2::virtual_key::vk_backspace, 0x7F,
                                                 moka::vt::test::p::with::ctrl),
                     "\b");
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::sequence(moka::ps2::virtual_key::vk_tab, '\t'),
                     "\t");
    MOKA_CHECK_EQUAL(context,
                     moka::vt::test::p::sequence(moka::ps2::virtual_key::vk_tab, NO_ASCII,
                                                 moka::vt::test::p::with::shift),
                     moka::vt::test::caret("^[[Z"));

    context.set_case("keys: special keys");
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::sequence(moka::ps2::virtual_key::vk_up, NO_ASCII),
                     moka::vt::test::caret("^[[A"));
    MOKA_CHECK_EQUAL(context,
                     moka::vt::test::p::sequence(moka::ps2::virtual_key::vk_kp_end, NO_ASCII),
                     moka::vt::test::caret("^[[F"));
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::sequence(moka::ps2::virtual_key::vk_delete, 0x7F),
                     moka::vt::test::caret("^[[3~"));
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::sequence(moka::ps2::virtual_key::vk_f1, NO_ASCII),
                     moka::vt::test::caret("^[OP"));
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::sequence(moka::ps2::virtual_key::vk_f12, NO_ASCII),
                     moka::vt::test::caret("^[[24~"));

    context.set_case("keys: special keys with modifiers");
    MOKA_CHECK_EQUAL(context,
                     moka::vt::test::p::sequence(moka::ps2::virtual_key::vk_left, NO_ASCII,
                                                 moka::vt::test::p::with::ctrl),
                     moka::vt::test::caret("^[[1;5D"));
    MOKA_CHECK_EQUAL(context,
                     moka::vt::test::p::sequence(moka::ps2::virtual_key::vk_f1, NO_ASCII,
                                                 moka::vt::test::p::with::shift),
                     moka::vt::test::caret("^[[1;2P"));
    MOKA_CHECK_EQUAL(context,
                     moka::vt::test::p::sequence(moka::ps2::virtual_key::vk_f5, NO_ASCII,
                                                 moka::vt::test::p::with::shift),
                     moka::vt::test::caret("^[[15;2~"));
    MOKA_CHECK_EQUAL(context,
                     moka::vt::test::p::sequence(moka::ps2::virtual_key::vk_pageup, NO_ASCII,
                                                 moka::vt::test::p::with::alt),
                     moka::vt::test::caret("^[[5;3~"));
    MOKA_CHECK_EQUAL(context,
                     moka::vt::test::p::sequence(moka::ps2::virtual_key::vk_f12, NO_ASCII,
                                                 moka::vt::test::p::with::ctrl_shift),
                     moka::vt::test::caret("^[[24;6~"));

    context.set_case("keys: nothing to send");
    MOKA_CHECK_EQUAL(context,
                     moka::vt::test::p::sequence(moka::ps2::virtual_key::vk_a, 'a',
                                                 moka::vt::test::p::with::nothing, false),
                     "");
    MOKA_CHECK_EQUAL(context,
                     moka::vt::test::p::sequence(moka::ps2::virtual_key::vk_lshift, NO_ASCII,
                                                 moka::vt::test::p::with::shift),
                     "");
    // SCROLL LOCK переключает раскладку: знаков XON и XOFF драйвера он не шлёт.
    MOKA_CHECK_EQUAL(context,
                     moka::vt::test::p::sequence(moka::ps2::virtual_key::vk_scrolllock, 0x11), "");
    MOKA_CHECK_EQUAL(context,
                     moka::vt::test::p::sequence(moka::ps2::virtual_key::vk_scrolllock, 0x13), "");

    context.set_case("keys: Russian letters");
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::russian(0x15, moka::ps2::virtual_key::vk_q, 'q'),
                     "й");
    MOKA_CHECK_EQUAL(context,
                     moka::vt::test::p::russian(0x15, moka::ps2::virtual_key::vk_Q, 'Q',
                                                moka::vt::test::p::with::shift),
                     "Й");
    MOKA_CHECK_EQUAL(context,
                     moka::vt::test::p::russian(0x15, moka::ps2::virtual_key::vk_Q, 'Q',
                                                moka::vt::test::p::with::caps_lock),
                     "Й");
    MOKA_CHECK_EQUAL(context,
                     moka::vt::test::p::russian(0x15, moka::ps2::virtual_key::vk_q, 'q',
                                                moka::vt::test::p::with::shift_caps_lock),
                     "й");
    MOKA_CHECK_EQUAL(context,
                     moka::vt::test::p::russian(0x0E, moka::ps2::virtual_key::vk_graveaccent, '`'),
                     "ё");
    MOKA_CHECK_EQUAL(context,
                     moka::vt::test::p::russian(0x0E, moka::ps2::virtual_key::vk_tilde, '~',
                                                moka::vt::test::p::with::shift),
                     "Ё");
    // Буква на клавише знака: CAPS LOCK делает её заглавной.
    MOKA_CHECK_EQUAL(context,
                     moka::vt::test::p::russian(0x4C, moka::ps2::virtual_key::vk_semicolon, ';',
                                                moka::vt::test::p::with::caps_lock),
                     "Ж");
    MOKA_CHECK_EQUAL(context,
                     moka::vt::test::p::russian(0x4A, moka::ps2::virtual_key::vk_slash, '/'), ".");

    context.set_case("keys: Russian signs");
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::russian(0x26, moka::ps2::virtual_key::vk_3, '3'),
                     "3");
    MOKA_CHECK_EQUAL(context,
                     moka::vt::test::p::russian(0x26, moka::ps2::virtual_key::vk_hash, '#',
                                                moka::vt::test::p::with::shift),
                     "№");
    MOKA_CHECK_EQUAL(context,
                     moka::vt::test::p::russian(0x4A, moka::ps2::virtual_key::vk_question, '?',
                                                moka::vt::test::p::with::shift),
                     ",");
    // У знаков CAPS LOCK ничего не меняет.
    MOKA_CHECK_EQUAL(context,
                     moka::vt::test::p::russian(0x4A, moka::ps2::virtual_key::vk_slash, '/',
                                                moka::vt::test::p::with::caps_lock),
                     ".");
    MOKA_CHECK_EQUAL(context,
                     moka::vt::test::p::russian(0x5D, moka::ps2::virtual_key::vk_verticalbar, '|',
                                                moka::vt::test::p::with::shift),
                     "/");
    // Клавиши, у которых знаки те же, что в US, дают знаки драйвера.
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::russian(0x16, moka::ps2::virtual_key::vk_1, '1'),
                     "1");
    MOKA_CHECK_EQUAL(context,
                     moka::vt::test::p::russian(0x16, moka::ps2::virtual_key::vk_exclaim, '!',
                                                moka::vt::test::p::with::shift),
                     "!");

    context.set_case("keys: Russian layout, Ctrl, Alt and special keys");
    // С Ctrl и Alt — латинская буква клавиши: Ctrl+Ы — Ctrl+S, Alt+Ы — ESC s.
    MOKA_CHECK_EQUAL(context,
                     moka::vt::test::p::russian(0x1B, moka::ps2::virtual_key::vk_s, 0x13,
                                                moka::vt::test::p::with::ctrl),
                     "\x13");
    MOKA_CHECK_EQUAL(context,
                     moka::vt::test::p::russian(0x1B, moka::ps2::virtual_key::vk_s, 's',
                                                moka::vt::test::p::with::alt),
                     moka::vt::test::caret("^[s"));
    MOKA_CHECK_EQUAL(context,
                     moka::vt::test::p::russian(0xE0, moka::ps2::virtual_key::vk_up, NO_ASCII),
                     moka::vt::test::caret("^[[A"));
    // Без SCROLL LOCK скан-код клавиши ничего не меняет.
    moka::ps2::virtual_key_item q = moka::vt::test::p::event(
        moka::ps2::virtual_key::vk_q, 'q', moka::vt::test::p::with::nothing, true);
    q.scancode[0] = 0x15;
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::bytes_of(q), "q");
}
