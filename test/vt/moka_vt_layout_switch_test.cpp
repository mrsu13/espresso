/**
 * @file moka_vt_layout_switch_test.cpp
 * @brief Проверки переключателя раскладки moka::vt::layout_switch.
 */

#include "moka_vt_tests.h"

#include "moka_ps2_virtual_key.h"
#include "moka_vt_layout_switch.h"

#include <initializer_list>
#include <string>


namespace moka::vt::test::p
{

/** @brief Нажатие или отпускание клавиши. */
struct key_step
{
    /** @brief Виртуальная клавиша. */
    moka::ps2::virtual_key vk = moka::ps2::virtual_key::vk_none;

    /** @brief @c true — нажатие, @c false — отпускание. */
    bool is_down = false;
};

/**
 * @brief Возвращает нажатие клавиши.
 * @param vk Виртуальная клавиша.
 * @return Шаг.
 */
constexpr moka::vt::test::p::key_step down(moka::ps2::virtual_key vk)
{
    return {vk, true};
}

/**
 * @brief Возвращает отпускание клавиши.
 * @param vk Виртуальная клавиша.
 * @return Шаг.
 */
constexpr moka::vt::test::p::key_step up(moka::ps2::virtual_key vk)
{
    return {vk, false};
}

/**
 * @brief Отдаёт новому переключателю нажатия и отпускания по порядку.
 * @param steps Нажатия и отпускания.
 * @return По знаку на шаг: «1» — шаг переключил раскладку, «0» — нет.
 */
std::string switches(std::initializer_list<moka::vt::test::p::key_step> steps)
{
    moka::vt::layout_switch layout_switch;
    std::string result;
    for (const moka::vt::test::p::key_step &step : steps)
        result += layout_switch.feed(step.vk, step.is_down) ? '1' : '0';
    return result;
}

}


// Открытые

void moka::vt::test::layout_switch_tests(moka::test::context &context)
{
    constexpr moka::ps2::virtual_key LEFT_CTRL = moka::ps2::virtual_key::vk_lctrl;
    constexpr moka::ps2::virtual_key RIGHT_CTRL = moka::ps2::virtual_key::vk_rctrl;
    constexpr moka::ps2::virtual_key LEFT_SHIFT = moka::ps2::virtual_key::vk_lshift;
    constexpr moka::ps2::virtual_key LEFT_ALT = moka::ps2::virtual_key::vk_lalt;
    constexpr moka::ps2::virtual_key END = moka::ps2::virtual_key::vk_end;
    constexpr moka::ps2::virtual_key A = moka::ps2::virtual_key::vk_a;

    context.set_case("layout switch: Ctrl+Shift");
    MOKA_CHECK_EQUAL(context,
                     moka::vt::test::p::switches(
                         {moka::vt::test::p::down(LEFT_CTRL), moka::vt::test::p::down(LEFT_SHIFT),
                          moka::vt::test::p::up(LEFT_SHIFT), moka::vt::test::p::up(LEFT_CTRL)}),
                     "0010");
    MOKA_CHECK_EQUAL(context,
                     moka::vt::test::p::switches(
                         {moka::vt::test::p::down(LEFT_SHIFT), moka::vt::test::p::down(LEFT_CTRL),
                          moka::vt::test::p::up(LEFT_CTRL), moka::vt::test::p::up(LEFT_SHIFT)}),
                     "0010");
    MOKA_CHECK_EQUAL(context,
                     moka::vt::test::p::switches(
                         {moka::vt::test::p::down(RIGHT_CTRL), moka::vt::test::p::down(LEFT_SHIFT),
                          moka::vt::test::p::up(RIGHT_CTRL), moka::vt::test::p::up(LEFT_SHIFT)}),
                     "0010");
    // Ctrl держат, Shift нажимают дважды — раскладка переключается дважды.
    MOKA_CHECK_EQUAL(context,
                     moka::vt::test::p::switches(
                         {moka::vt::test::p::down(LEFT_CTRL), moka::vt::test::p::down(LEFT_SHIFT),
                          moka::vt::test::p::up(LEFT_SHIFT), moka::vt::test::p::down(LEFT_SHIFT),
                          moka::vt::test::p::up(LEFT_SHIFT), moka::vt::test::p::up(LEFT_CTRL)}),
                     "001010");
    // Повторы нажатия Shift, пока его держат.
    MOKA_CHECK_EQUAL(context,
                     moka::vt::test::p::switches(
                         {moka::vt::test::p::down(LEFT_CTRL), moka::vt::test::p::down(LEFT_SHIFT),
                          moka::vt::test::p::down(LEFT_SHIFT), moka::vt::test::p::down(LEFT_SHIFT),
                          moka::vt::test::p::up(LEFT_SHIFT), moka::vt::test::p::up(LEFT_CTRL)}),
                     "000010");

    context.set_case("layout switch: other keys");
    // Ctrl+Shift+End — сочетание, а не переключение.
    MOKA_CHECK_EQUAL(context,
                     moka::vt::test::p::switches(
                         {moka::vt::test::p::down(LEFT_CTRL), moka::vt::test::p::down(LEFT_SHIFT),
                          moka::vt::test::p::down(END), moka::vt::test::p::up(END),
                          moka::vt::test::p::up(LEFT_SHIFT), moka::vt::test::p::up(LEFT_CTRL)}),
                     "000000");
    // После сочетания новое нажатие Shift снова переключает.
    MOKA_CHECK_EQUAL(context,
                     moka::vt::test::p::switches(
                         {moka::vt::test::p::down(LEFT_CTRL), moka::vt::test::p::down(LEFT_SHIFT),
                          moka::vt::test::p::down(END), moka::vt::test::p::up(END),
                          moka::vt::test::p::up(LEFT_SHIFT), moka::vt::test::p::down(LEFT_SHIFT),
                          moka::vt::test::p::up(LEFT_SHIFT), moka::vt::test::p::up(LEFT_CTRL)}),
                     "00000010");
    MOKA_CHECK_EQUAL(context,
                     moka::vt::test::p::switches(
                         {moka::vt::test::p::down(LEFT_CTRL), moka::vt::test::p::up(LEFT_CTRL),
                          moka::vt::test::p::down(LEFT_SHIFT), moka::vt::test::p::up(LEFT_SHIFT)}),
                     "0000");
    // С Alt — не переключение, нажат ли он до Ctrl+Shift или после.
    MOKA_CHECK_EQUAL(context,
                     moka::vt::test::p::switches(
                         {moka::vt::test::p::down(LEFT_ALT), moka::vt::test::p::down(LEFT_CTRL),
                          moka::vt::test::p::down(LEFT_SHIFT), moka::vt::test::p::up(LEFT_SHIFT),
                          moka::vt::test::p::up(LEFT_CTRL), moka::vt::test::p::up(LEFT_ALT)}),
                     "000000");
    MOKA_CHECK_EQUAL(context,
                     moka::vt::test::p::switches(
                         {moka::vt::test::p::down(LEFT_CTRL), moka::vt::test::p::down(LEFT_SHIFT),
                          moka::vt::test::p::down(LEFT_ALT), moka::vt::test::p::up(LEFT_ALT),
                          moka::vt::test::p::up(LEFT_SHIFT), moka::vt::test::p::up(LEFT_CTRL)}),
                     "000000");
    // Клавиша, нажатая до Ctrl+Shift и отпущенная при них, не мешает.
    MOKA_CHECK_EQUAL(context,
                     moka::vt::test::p::switches(
                         {moka::vt::test::p::down(A), moka::vt::test::p::down(LEFT_CTRL),
                          moka::vt::test::p::down(LEFT_SHIFT), moka::vt::test::p::up(A),
                          moka::vt::test::p::up(LEFT_SHIFT), moka::vt::test::p::up(LEFT_CTRL)}),
                     "000010");
}
