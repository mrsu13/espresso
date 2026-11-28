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
};

/**
 * @brief Возвращает байты, которые даёт нажатие клавиши.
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
    moka::ps2::virtual_key_item item{};
    item.vk = vk;
    item.down = is_down ? 1 : 0;
    item.ascii = static_cast<std::uint8_t>(ascii);
    item.shift = modifiers == moka::vt::test::p::with::shift
        || modifiers == moka::vt::test::p::with::ctrl_shift;
    item.lalt = modifiers == moka::vt::test::p::with::alt;
    item.ctrl = modifiers == moka::vt::test::p::with::ctrl
        || modifiers == moka::vt::test::p::with::ctrl_shift;

    std::array<char, moka::vt::MAX_KEY_SEQUENCE> bytes{};
    const int length = moka::vt::key_sequence(item, bytes);
    return std::string(bytes.data(), static_cast<std::size_t>(length));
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
}
