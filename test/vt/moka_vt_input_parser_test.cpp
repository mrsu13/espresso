/**
 * @file moka_vt_input_parser_test.cpp
 * @brief Проверки разборщика ввода moka::vt::input_parser.
 */

#include "moka_vt_tests.h"

#include "moka_ps2_virtual_key.h"
#include "moka_ps2_virtual_key_item.h"
#include "moka_vt_config.h"
#include "moka_vt_controls.h"
#include "moka_vt_input_parser.h"
#include "moka_vt_key_event.h"
#include "moka_vt_keys.h"
#include "moka_vt_mouse_event.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string_view>
#include <vector>


namespace moka::vt::test::p
{

/**
 * @brief Разбирает байты и возвращает значения событий.
 * @param parser Разборщик.
 * @param text Байты; @c ^[ — ESC (moka::vt::test::caret()).
 * @param is_timed_out Вызвать ли в конце time_out(), если разборщик ждёт продолжения.
 * @return Значения событий по порядку.
 */
std::vector<std::uint32_t> parse_input(moka::vt::input_parser &parser, std::string_view text,
                                       bool is_timed_out)
{
    std::vector<std::uint32_t> keys;
    for (const char byte : moka::vt::test::caret(text))
    {
        if (const std::optional<moka::vt::key_event> key =
                parser.feed(static_cast<std::uint8_t>(byte)))
            keys.push_back(key->value());
    }
    if (is_timed_out && parser.is_pending())
    {
        if (const std::optional<moka::vt::key_event> key = parser.time_out())
            keys.push_back(key->value());
    }
    return keys;
}

/**
 * @brief Разбирает байты новым разборщиком и возвращает единственное событие.
 * @param text Байты; @c ^[ — ESC.
 * @param is_timed_out Вызвать ли в конце time_out().
 * @return Значение события; 0xFFFFFFFF — событий не одно.
 */
std::uint32_t parse_single(std::string_view text, bool is_timed_out = false)
{
    moka::vt::input_parser parser;
    const std::vector<std::uint32_t> keys =
        moka::vt::test::p::parse_input(parser, text, is_timed_out);
    return keys.size() == 1 ? keys[0] : 0xFFFFFFFF;
}

/**
 * @brief Возвращает значение события особой клавиши.
 * @param key Клавиша.
 * @param modifiers Признаки moka::vt::key_event.
 * @return Значение события.
 */
/**
 * @brief Разбирает байты и возвращает событие мыши, которое они дали последним.
 * @param parser Разборщик.
 * @param text Байты; @c ^[ — ESC.
 * @return Событие мыши; ничего, если его не было или байты дали событие клавиатуры.
 */
std::optional<moka::vt::mouse_event> parse_mouse(moka::vt::input_parser &parser,
                                                 std::string_view text)
{
    std::optional<moka::vt::mouse_event> event;
    for (const char byte : moka::vt::test::caret(text))
    {
        if (parser.feed(static_cast<std::uint8_t>(byte)))
            return std::nullopt;
        if (const std::optional<moka::vt::mouse_event> mouse = parser.take_mouse())
            event = mouse;
    }
    return event;
}

/**
 * @brief Собирает событие мыши — для сравнения в проверках.
 * @param type Что случилось.
 * @param button Кнопка.
 * @param column Столбец, с 0.
 * @param row Строка, с 0.
 * @param modifiers Признаки клавиш-модификаторов.
 * @return Событие.
 */
moka::vt::mouse_event mouse(moka::vt::mouse_event::event_type type,
                            moka::vt::mouse_event::mouse_button button, int column, int row,
                            std::uint32_t modifiers = 0)
{
    return moka::vt::mouse_event{
        .type = type, .button = button, .column = column, .row = row, .modifiers = modifiers};
}

std::uint32_t special_value(moka::vt::special_key key, std::uint32_t modifiers = 0)
{
    return moka::vt::key_event{key, modifiers}.value();
}

/**
 * @brief Переводит нажатие клавиши PS/2 в байты (moka::vt::key_sequence()) и разбирает их.
 * @param vk Виртуальная клавиша.
 * @param ascii Знак, который дал бы драйвер клавиатуры; 0xFF — нет знака.
 * @param is_shift Нажат ли Shift.
 * @param is_alt Нажат ли Alt.
 * @param is_ctrl Нажат ли Ctrl.
 * @return Значение события; 0xFFFFFFFF — событий не одно.
 */
std::uint32_t parse_ps2_key(moka::ps2::virtual_key vk, int ascii, bool is_shift, bool is_alt,
                            bool is_ctrl)
{
    moka::ps2::virtual_key_item item{};
    item.vk = vk;
    item.down = 1;
    item.ascii = static_cast<std::uint8_t>(ascii);
    item.shift = is_shift ? 1 : 0;
    item.lalt = is_alt ? 1 : 0;
    item.ctrl = is_ctrl ? 1 : 0;
    std::array<char, moka::vt::MAX_KEY_SEQUENCE> bytes{};
    const int length = moka::vt::key_sequence(item, bytes);
    // Alt+знак — это ESC и знак: без time_out() ESC в конце ждал бы продолжения.
    return moka::vt::test::p::parse_single(
        std::string_view{bytes.data(), static_cast<std::size_t>(length)}, true);
}

}


/**
 * @brief Проверяет разборщик ввода.
 * @param context Счёт проверок.
 */
void moka::vt::test::input_parser_tests(moka::test::context &context)
{


    context.set_case("characters");
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::parse_single("a"), 'a');
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::parse_single("\x01"), 0x01);
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::parse_single("\x7f"), moka::vt::DEL);
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::parse_single("\t"), moka::vt::HT);
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::parse_single("ж"), 0x0436);
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::parse_single("€"), 0x20AC);
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::parse_single("\xF0\x9F\x98\x80"), 0x1F600);

    context.set_case("broken UTF-8");
    {
        moka::vt::input_parser parser;
        // Начатый знак обрывает ASCII: знак отбрасывается, буква остаётся.
        const std::vector<std::uint32_t> keys =
            moka::vt::test::p::parse_input(parser, "\xD0z", false);
        MOKA_CHECK_EQUAL(context, static_cast<long long>(keys.size()), 1);
        MOKA_CHECK(context, !keys.empty() && keys[0] == 'z');
    }
    MOKA_CHECK_EQUAL(context,
                     moka::vt::test::p::parse_single("\xC0\x80"
                                                     "a"),
                     'a');
    MOKA_CHECK_EQUAL(context,
                     moka::vt::test::p::parse_single("\xE0\x80\x80"
                                                     "b"),
                     'b');
    MOKA_CHECK_EQUAL(context,
                     moka::vt::test::p::parse_single("\xED\xA0\x80"
                                                     "c"),
                     'c');
    MOKA_CHECK_EQUAL(context,
                     moka::vt::test::p::parse_single("\x80"
                                                     "d"),
                     'd');
    {
        moka::vt::input_parser parser;
        parser.feed(0xD0);
        MOKA_CHECK(context, parser.is_pending());
        MOKA_CHECK(context, !parser.time_out());
        MOKA_CHECK(context, !parser.is_pending());
    }

    context.set_case("Enter");
    {
        moka::vt::input_parser parser;
        const std::vector<std::uint32_t> keys =
            moka::vt::test::p::parse_input(parser, "\r\n\r\r\nx\n", false);
        const std::vector<std::uint32_t> expected{moka::vt::CR, moka::vt::CR, moka::vt::CR, 'x',
                                                  moka::vt::LF};
        MOKA_CHECK(context, keys == expected);
    }
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::parse_single("\n"), moka::vt::LF);

    context.set_case("Esc and Alt");
    {
        moka::vt::input_parser parser;
        MOKA_CHECK(context, !parser.feed(moka::vt::ESC));
        MOKA_CHECK(context, parser.is_pending());
        const std::optional<moka::vt::key_event> key = parser.time_out();
        MOKA_CHECK(context, key && key->value() == moka::vt::ESC);
        MOKA_CHECK(context, !parser.is_pending());
    }
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::parse_single("^[b"),
                     'b' | moka::vt::key_event::ALT);
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::parse_single("^[\x7f"),
                     moka::vt::DEL | moka::vt::key_event::ALT);
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::parse_single("^[\r"),
                     moka::vt::CR | moka::vt::key_event::ALT);
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::parse_single("^[ж"),
                     0x0436 | moka::vt::key_event::ALT);
    {
        // Второй ESC делает первый клавишей Esc и сам ждёт продолжения.
        moka::vt::input_parser parser;
        const std::vector<std::uint32_t> keys =
            moka::vt::test::p::parse_input(parser, "^[^[", true);
        const std::vector<std::uint32_t> expected{moka::vt::ESC, moka::vt::ESC};
        MOKA_CHECK(context, keys == expected);
    }
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::parse_single("^[[", true),
                     '[' | moka::vt::key_event::ALT);
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::parse_single("^[O", true),
                     'O' | moka::vt::key_event::ALT);
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::parse_single("^[[1;", true), 0xFFFFFFFF);

    context.set_case("cursor keys");
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::parse_single("^[[A"),
                     moka::vt::test::p::special_value(moka::vt::special_key::up));
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::parse_single("^[[B"),
                     moka::vt::test::p::special_value(moka::vt::special_key::down));
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::parse_single("^[[C"),
                     moka::vt::test::p::special_value(moka::vt::special_key::right));
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::parse_single("^[[D"),
                     moka::vt::test::p::special_value(moka::vt::special_key::left));
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::parse_single("^[OA"),
                     moka::vt::test::p::special_value(moka::vt::special_key::up));
    MOKA_CHECK_EQUAL(
        context, moka::vt::test::p::parse_single("^[[1;5D"),
        moka::vt::test::p::special_value(moka::vt::special_key::left, moka::vt::key_event::CTRL));
    MOKA_CHECK_EQUAL(
        context, moka::vt::test::p::parse_single("^[[1;2C"),
        moka::vt::test::p::special_value(moka::vt::special_key::right, moka::vt::key_event::SHIFT));
    MOKA_CHECK_EQUAL(
        context, moka::vt::test::p::parse_single("^[[1;3A"),
        moka::vt::test::p::special_value(moka::vt::special_key::up, moka::vt::key_event::ALT));
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::parse_single("^[[1;8B"),
                     moka::vt::test::p::special_value(moka::vt::special_key::down,
                                                      moka::vt::key_event::SHIFT
                                                          | moka::vt::key_event::ALT
                                                          | moka::vt::key_event::CTRL));

    context.set_case("Home and End variants");
    for (const std::string_view text : {"^[[H", "^[[1~", "^[[7~", "^[OH"})
        MOKA_CHECK_EQUAL(context, moka::vt::test::p::parse_single(text),
                         moka::vt::test::p::special_value(moka::vt::special_key::home));
    for (const std::string_view text : {"^[[F", "^[[4~", "^[[8~", "^[OF"})
        MOKA_CHECK_EQUAL(context, moka::vt::test::p::parse_single(text),
                         moka::vt::test::p::special_value(moka::vt::special_key::end));

    context.set_case("numbered keys");
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::parse_single("^[[2~"),
                     moka::vt::test::p::special_value(moka::vt::special_key::insert));
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::parse_single("^[[3~"),
                     moka::vt::test::p::special_value(moka::vt::special_key::del));
    MOKA_CHECK_EQUAL(
        context, moka::vt::test::p::parse_single("^[[3;5~"),
        moka::vt::test::p::special_value(moka::vt::special_key::del, moka::vt::key_event::CTRL));
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::parse_single("^[[5~"),
                     moka::vt::test::p::special_value(moka::vt::special_key::page_up));
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::parse_single("^[[6~"),
                     moka::vt::test::p::special_value(moka::vt::special_key::page_down));
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::parse_single("^[[15~"),
                     moka::vt::test::p::special_value(moka::vt::special_key::f5));
    MOKA_CHECK_EQUAL(
        context, moka::vt::test::p::parse_single("^[[15;2~"),
        moka::vt::test::p::special_value(moka::vt::special_key::f5, moka::vt::key_event::SHIFT));
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::parse_single("^[[21~"),
                     moka::vt::test::p::special_value(moka::vt::special_key::f10));
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::parse_single("^[[24~"),
                     moka::vt::test::p::special_value(moka::vt::special_key::f12));
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::parse_single("^[[11~"),
                     moka::vt::test::p::special_value(moka::vt::special_key::f1));

    context.set_case("function keys F1-F4");
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::parse_single("^[OP"),
                     moka::vt::test::p::special_value(moka::vt::special_key::f1));
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::parse_single("^[OS"),
                     moka::vt::test::p::special_value(moka::vt::special_key::f4));
    MOKA_CHECK_EQUAL(
        context, moka::vt::test::p::parse_single("^[[1;2P"),
        moka::vt::test::p::special_value(moka::vt::special_key::f1, moka::vt::key_event::SHIFT));
    MOKA_CHECK_EQUAL(
        context, moka::vt::test::p::parse_single("^[O2Q"),
        moka::vt::test::p::special_value(moka::vt::special_key::f2, moka::vt::key_event::SHIFT));

    context.set_case("Shift+Tab");
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::parse_single("^[[Z"),
                     moka::vt::HT | moka::vt::key_event::SHIFT);

    context.set_case("unknown sequences");
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::parse_single("^[[99~x"), 'x');
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::parse_single("^[[?1;2cx"), 'x');
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::parse_single("^[[<0;10;20Mx"), 'x');
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::parse_single("^[[ qx"), 'x');
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::parse_single("^[OXx"), 'x');

    context.set_case("broken sequences");
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::parse_single("^[[1\r"), moka::vt::CR);
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::parse_single("^[[^[[A"),
                     moka::vt::test::p::special_value(moka::vt::special_key::up));
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::parse_single("^[[99999999999~x"), 'x');
    {
        moka::vt::input_parser parser;
        parser.feed(moka::vt::ESC);
        parser.feed('[');
        parser.reset();
        MOKA_CHECK(context, !parser.is_pending());
        const std::optional<moka::vt::key_event> key = parser.feed('A');
        MOKA_CHECK(context, key && key->value() == 'A');
    }

    context.set_case("PS/2 keys round trip");
    MOKA_CHECK_EQUAL(
        context,
        moka::vt::test::p::parse_ps2_key(moka::ps2::virtual_key::vk_left, 0xFF, false, false, true),
        moka::vt::test::p::special_value(moka::vt::special_key::left, moka::vt::key_event::CTRL));
    MOKA_CHECK_EQUAL(
        context,
        moka::vt::test::p::parse_ps2_key(moka::ps2::virtual_key::vk_f5, 0xFF, true, false, false),
        moka::vt::test::p::special_value(moka::vt::special_key::f5, moka::vt::key_event::SHIFT));
    MOKA_CHECK_EQUAL(
        context,
        moka::vt::test::p::parse_ps2_key(moka::ps2::virtual_key::vk_f1, 0xFF, false, false, false),
        moka::vt::test::p::special_value(moka::vt::special_key::f1));
    MOKA_CHECK_EQUAL(context,
                     moka::vt::test::p::parse_ps2_key(moka::ps2::virtual_key::vk_delete, 0xFF,
                                                      false, false, false),
                     moka::vt::test::p::special_value(moka::vt::special_key::del));
    MOKA_CHECK_EQUAL(
        context,
        moka::vt::test::p::parse_ps2_key(moka::ps2::virtual_key::vk_pageup, 0xFF, false, true,
                                         false),
        moka::vt::test::p::special_value(moka::vt::special_key::page_up, moka::vt::key_event::ALT));
    MOKA_CHECK_EQUAL(
        context,
        moka::vt::test::p::parse_ps2_key(moka::ps2::virtual_key::vk_x, 'x', false, true, false),
        'x' | moka::vt::key_event::ALT);
    MOKA_CHECK_EQUAL(
        context,
        moka::vt::test::p::parse_ps2_key(moka::ps2::virtual_key::vk_tab, '\t', true, false, false),
        moka::vt::HT | moka::vt::key_event::SHIFT);
    MOKA_CHECK_EQUAL(context,
                     moka::vt::test::p::parse_ps2_key(moka::ps2::virtual_key::vk_backspace, 0x08,
                                                      false, false, false),
                     moka::vt::DEL);
    MOKA_CHECK_EQUAL(context,
                     moka::vt::test::p::parse_ps2_key(moka::ps2::virtual_key::vk_backspace, 0x08,
                                                      false, false, true),
                     moka::vt::BS);
    MOKA_CHECK_EQUAL(context,
                     moka::vt::test::p::parse_ps2_key(moka::ps2::virtual_key::vk_escape, 0x1B,
                                                      false, false, false),
                     moka::vt::ESC);

    context.set_case("mouse reports");
    {
        moka::vt::input_parser parser;
        MOKA_CHECK(context,
                   moka::vt::test::p::parse_mouse(parser, "^[[<0;5;3M")
                       == moka::vt::test::p::mouse(moka::vt::mouse_event::event_type::press,
                                                   moka::vt::mouse_event::mouse_button::left, 4,
                                                   2));
        MOKA_CHECK(context,
                   moka::vt::test::p::parse_mouse(parser, "^[[<2;1;1m")
                       == moka::vt::test::p::mouse(moka::vt::mouse_event::event_type::release,
                                                   moka::vt::mouse_event::mouse_button::right, 0,
                                                   0));
        MOKA_CHECK(context,
                   moka::vt::test::p::parse_mouse(parser, "^[[<1;7;9M")
                       == moka::vt::test::p::mouse(moka::vt::mouse_event::event_type::press,
                                                   moka::vt::mouse_event::mouse_button::middle, 6,
                                                   8));
        MOKA_CHECK(context,
                   moka::vt::test::p::parse_mouse(parser, "^[[<32;10;4M")
                       == moka::vt::test::p::mouse(moka::vt::mouse_event::event_type::move,
                                                   moka::vt::mouse_event::mouse_button::left, 9,
                                                   3));
        MOKA_CHECK(context,
                   moka::vt::test::p::parse_mouse(parser, "^[[<35;10;4M")
                       == moka::vt::test::p::mouse(moka::vt::mouse_event::event_type::move,
                                                   moka::vt::mouse_event::mouse_button::none, 9,
                                                   3));
        MOKA_CHECK(context,
                   moka::vt::test::p::parse_mouse(parser, "^[[<64;1;1M")
                       == moka::vt::test::p::mouse(moka::vt::mouse_event::event_type::wheel_up,
                                                   moka::vt::mouse_event::mouse_button::none, 0,
                                                   0));
        MOKA_CHECK(context,
                   moka::vt::test::p::parse_mouse(parser, "^[[<65;1;2M")
                       == moka::vt::test::p::mouse(moka::vt::mouse_event::event_type::wheel_down,
                                                   moka::vt::mouse_event::mouse_button::none, 0,
                                                   1));
        MOKA_CHECK(context,
                   moka::vt::test::p::parse_mouse(parser, "^[[<28;2;2M")
                       == moka::vt::test::p::mouse(moka::vt::mouse_event::event_type::press,
                                                   moka::vt::mouse_event::mouse_button::left, 1, 1,
                                                   moka::vt::key_event::SHIFT
                                                       | moka::vt::key_event::ALT
                                                       | moka::vt::key_event::CTRL));
        // Колесо вбок и испорченные отчёты событий не дают.
        MOKA_CHECK(context, !moka::vt::test::p::parse_mouse(parser, "^[[<66;1;1M"));
        MOKA_CHECK(context, !moka::vt::test::p::parse_mouse(parser, "^[[<0;0;5M"));
        MOKA_CHECK(context, !moka::vt::test::p::parse_mouse(parser, "^[[<0;5M"));
        MOKA_CHECK(context, !moka::vt::test::p::parse_mouse(parser, "^[[<0;5;5x"));
        MOKA_CHECK(context, !moka::vt::test::p::parse_mouse(parser, "^[[1<M"));
        // Ответ терминала по-прежнему пропускается целиком, а за ним — клавиша.
        MOKA_CHECK(context, !moka::vt::test::p::parse_mouse(parser, "^[[?1;2c"));
        MOKA_CHECK_EQUAL(context, moka::vt::test::p::parse_single("^[[?1;2cq"), 'q');
        // Отчёт, который не забрали, следующий байт отбрасывает.
        moka::vt::test::p::parse_mouse(parser, "^[[<0;1;1M");
        MOKA_CHECK(context, parser.feed('x').has_value());
        MOKA_CHECK(context, !parser.take_mouse());
        // Отчёт мыши — не событие клавиатуры.
        MOKA_CHECK(context, moka::vt::test::p::parse_input(parser, "^[[<0;1;1M", false).empty());
    }
}
