/**
 * @file moka_vt_screen_test.cpp
 * @brief Проверки модели экрана moka::vt::screen.
 */

#include "moka_vt_tests.h"

#include "moka_vt_cell.h"
#include "moka_vt_parser.h"
#include "moka_vt_screen.h"

#include <array>
#include <cstdint>
#include <string>
#include <string_view>


namespace moka::vt::test::p
{

/**
 * @brief Экран с разборщиком: то, что выведено в терминал, сразу оказывается на экране.
 */
class terminal
{

public:

    terminal(int columns, int rows);

    void write(std::string_view text);
    std::string row(int row) const;
    std::string view_row(int row) const;

    /** @brief Проверяемый экран. */
    moka::vt::screen screen;

    /** @brief Разборщик, исполнитель которого — @c screen. */
    moka::vt::parser parser;
};

/**
 * @brief Дописывает знак в UTF-8.
 * @param text Строка.
 * @param code_point Код знака из основной плоскости.
 */
void append_utf8(std::string &text, std::uint32_t code_point)
{
    if (code_point < 0x80)
        text += static_cast<char>(code_point);
    else if (code_point < 0x800)
    {
        text += static_cast<char>(0xC0 | (code_point >> 6));
        text += static_cast<char>(0x80 | (code_point & 0x3F));
    }
    else
    {
        text += static_cast<char>(0xE0 | (code_point >> 12));
        text += static_cast<char>(0x80 | ((code_point >> 6) & 0x3F));
        text += static_cast<char>(0x80 | (code_point & 0x3F));
    }
}

}


/**
 * @brief Создаёт экран и разборщик.
 * @param columns Число столбцов.
 * @param rows Число строк.
 */
moka::vt::test::p::terminal::terminal(int columns, int rows)
    : screen{columns, rows}
    , parser{screen}
{
}

/**
 * @brief Выводит текст.
 * @param text Поток вывода; @c ^[ — ESC (moka::vt::test::caret()).
 */
void moka::vt::test::p::terminal::write(std::string_view text)
{
    parser.feed(moka::vt::test::caret(text));
}

/**
 * @brief Возвращает текст строки экрана без пробелов в конце.
 * @param row Строка, с 0.
 * @return Текст в UTF-8.
 */
std::string moka::vt::test::p::terminal::row(int row) const
{
    std::string text;
    for (int column = 0; column < screen.columns(); ++column)
        moka::vt::test::p::append_utf8(text, screen.cell(row, column).code_point);
    text.erase(text.find_last_not_of(' ') + 1);
    return text;
}

/**
 * @brief Возвращает текст строки, показанной на экране с учётом сдвига в историю.
 * @param row Строка экрана, с 0.
 * @return Текст в UTF-8 без пробелов в конце.
 */
std::string moka::vt::test::p::terminal::view_row(int row) const
{
    std::string text;
    for (int column = 0; column < screen.columns(); ++column)
        moka::vt::test::p::append_utf8(text, screen.view_cell(row, column).code_point);
    text.erase(text.find_last_not_of(' ') + 1);
    return text;
}


// Открытые

void moka::vt::test::screen_tests(moka::test::context &context)
{
    context.set_case("screen: print");
    {
        moka::vt::test::p::terminal t{10, 4};
        t.write("abc");
        MOKA_CHECK_EQUAL(context, t.row(0), "abc");
        MOKA_CHECK_EQUAL(context, t.screen.cursor_row(), 0);
        MOKA_CHECK_EQUAL(context, t.screen.cursor_column(), 3);
        t.write("\r\nЖ▶");
        MOKA_CHECK_EQUAL(context, t.row(1), "Ж▶");
        t.write("\xF0\x9F\x98\x80");
        MOKA_CHECK_EQUAL(context, t.screen.cell(1, 2).code_point, 0xFFFD);
    }

    context.set_case("screen: LF keeps the column");
    {
        moka::vt::test::p::terminal t{10, 4};
        t.write("ab\ncd");
        MOKA_CHECK_EQUAL(context, t.row(1), "  cd");
    }

    context.set_case("screen: deferred wrap");
    {
        moka::vt::test::p::terminal t{10, 4};
        t.write("0123456789");
        MOKA_CHECK_EQUAL(context, t.screen.cursor_row(), 0);
        MOKA_CHECK_EQUAL(context, t.screen.cursor_column(), 9);
        t.write("\r\nX");
        MOKA_CHECK_EQUAL(context, t.row(1), "X");
        t.write("\r\n0123456789Y");
        MOKA_CHECK_EQUAL(context, t.row(2), "0123456789");
        MOKA_CHECK_EQUAL(context, t.row(3), "Y");
    }

    context.set_case("screen: autowrap off");
    {
        moka::vt::test::p::terminal t{10, 4};
        t.write("^[[?7l0123456789AB");
        MOKA_CHECK_EQUAL(context, t.row(0), "012345678B");
        MOKA_CHECK_EQUAL(context, t.row(1), "");
    }

    context.set_case("screen: scroll and changes");
    {
        moka::vt::test::p::terminal t{10, 4};
        t.write("1\r\n2\r\n3\r\n4");
        t.screen.clear_changes();
        t.write("\r\n5");
        MOKA_CHECK_EQUAL(context, t.row(0), "2");
        MOKA_CHECK_EQUAL(context, t.row(3), "5");
        MOKA_CHECK_EQUAL(context, t.screen.pending_scroll(), 1);
        MOKA_CHECK_EQUAL(context, static_cast<long long>(t.screen.changed_rows()), 0b1000);
        t.screen.clear_changes();
        t.write("^[[2;1HZ");
        MOKA_CHECK_EQUAL(context, t.screen.pending_scroll(), 0);
        MOKA_CHECK_EQUAL(context, static_cast<long long>(t.screen.changed_rows()), 0b0010);
    }

    context.set_case("screen: changed columns");
    {
        // Only the cells that changed are marked: rendering redraws just
        // them. A row a scroll brings in with the default background stays
        // unmarked — rendering fills it as it shifts the picture — and the
        // marks move with their rows.
        moka::vt::test::p::terminal t{10, 4};
        t.write("1\r\n2\r\n3\r\n4");
        t.screen.clear_changes();
        t.write("^[[1;3HAB");
        MOKA_CHECK_EQUAL(context, static_cast<long long>(t.screen.changed_rows()), 0b0001);
        MOKA_CHECK_EQUAL(context, t.screen.changed_columns(0).first, 2);
        MOKA_CHECK_EQUAL(context, t.screen.changed_columns(0).last, 3);
        t.write("^[[1;8H^[[K");
        MOKA_CHECK_EQUAL(context, t.screen.changed_columns(0).first, 2);
        MOKA_CHECK_EQUAL(context, t.screen.changed_columns(0).last, 9);
        t.screen.clear_changes();
        t.write("^[[2;5H^[[2@");
        MOKA_CHECK_EQUAL(context, static_cast<long long>(t.screen.changed_rows()), 0b0010);
        MOKA_CHECK_EQUAL(context, t.screen.changed_columns(1).first, 4);
        MOKA_CHECK_EQUAL(context, t.screen.changed_columns(1).last, 9);
        t.screen.clear_changes();
        t.write("^[[4;1HX\r\n");
        MOKA_CHECK_EQUAL(context, t.screen.pending_scroll(), 1);
        MOKA_CHECK_EQUAL(context, static_cast<long long>(t.screen.changed_rows()), 0b0100);
        MOKA_CHECK_EQUAL(context, t.screen.changed_columns(2).first, 0);
        MOKA_CHECK_EQUAL(context, t.screen.changed_columns(2).last, 0);
        t.screen.clear_changes();
        t.write("^[[41m\r\n");
        MOKA_CHECK_EQUAL(context, static_cast<long long>(t.screen.changed_rows()), 0b1000);
        MOKA_CHECK_EQUAL(context, t.screen.changed_columns(3).first, 0);
        MOKA_CHECK_EQUAL(context, t.screen.changed_columns(3).last, 9);
    }

    context.set_case("screen: style as SGR");
    {
        // The sequence of a style sets that style whole, whatever was set
        // before it: the shell puts back a program's colours with it after
        // its own coloured prompt.
        moka::vt::test::p::terminal t{10, 2};
        std::array<char, moka::vt::style::SGR_SIZE> buffer{};
        MOKA_CHECK_EQUAL(context, std::string{t.screen.current_style().sgr(buffer)},
                         std::string{"\x1b[0m"});
        t.write("^[[1;3;7;31;104m");
        const moka::vt::style style = t.screen.current_style();
        const std::string sgr{style.sgr(buffer)};
        MOKA_CHECK_EQUAL(context, sgr, std::string{"\x1b[0;1;3;7;31;104m"});
        t.write("^[[0;4;93m");
        t.write(sgr);
        MOKA_CHECK_EQUAL(context, t.screen.current_style() == style, true);
    }

    context.set_case("screen: cursor movement");
    {
        moka::vt::test::p::terminal t{10, 4};
        t.write("^[[2;3HX^[[99;99HY^[[1;1H^[[3C^[[BZ");
        MOKA_CHECK_EQUAL(context, t.row(1), "  XZ");
        MOKA_CHECK_EQUAL(context, t.row(3), "         Y");
        t.write("^[[4;5H^[[2FA^[[EB^[[3GC^[[1dD");
        MOKA_CHECK_EQUAL(context, t.row(0), "   D");
        MOKA_CHECK_EQUAL(context, t.row(1), "A XZ");
        MOKA_CHECK_EQUAL(context, t.row(2), "B C");
        t.write("^[[1;1Ha\tb");
        MOKA_CHECK_EQUAL(context, t.screen.cell(0, 8).code_point, 'b');
    }

    context.set_case("screen: erase");
    {
        moka::vt::test::p::terminal t{10, 4};
        t.write("0123456789\r\nabcdefghij\r\nABCDEFGHIJ");
        t.write("^[[2;4H^[[K");
        MOKA_CHECK_EQUAL(context, t.row(1), "abc");
        t.write("^[[3;4H^[[1K");
        MOKA_CHECK_EQUAL(context, t.row(2), "    EFGHIJ");
        t.write("^[[1;5H^[[44m^[[J");
        MOKA_CHECK_EQUAL(context, t.row(0), "0123");
        MOKA_CHECK_EQUAL(context, t.row(2), "");
        MOKA_CHECK_EQUAL(context, t.screen.cell(3, 0).style.background, 4);
        t.write("^[[2J");
        MOKA_CHECK_EQUAL(context, t.row(0), "");
    }

    context.set_case("screen: insert and delete characters");
    {
        moka::vt::test::p::terminal t{10, 4};
        t.write("abcdef\r^[[2@");
        MOKA_CHECK_EQUAL(context, t.row(0), "  abcdef");
        t.write("^[[2P");
        MOKA_CHECK_EQUAL(context, t.row(0), "abcdef");
        t.write("^[[3X");
        MOKA_CHECK_EQUAL(context, t.row(0), "   def");
        t.write("^[[1;9H^[[5@");
        MOKA_CHECK_EQUAL(context, t.row(0), "   def");
    }

    context.set_case("screen: insert and delete lines");
    {
        moka::vt::test::p::terminal t{10, 4};
        t.write("1\r\n2\r\n3\r\n4^[[2;1H^[[L");
        MOKA_CHECK_EQUAL(context, t.row(1), "");
        MOKA_CHECK_EQUAL(context, t.row(2), "2");
        MOKA_CHECK_EQUAL(context, t.row(3), "3");
        t.write("^[[2M");
        MOKA_CHECK_EQUAL(context, t.row(1), "3");
        MOKA_CHECK_EQUAL(context, t.row(2), "");
    }

    context.set_case("screen: scroll region");
    {
        moka::vt::test::p::terminal t{10, 4};
        t.write("top^[[4;1Hbottom^[[2;3r");
        MOKA_CHECK_EQUAL(context, t.screen.cursor_row(), 0);
        t.screen.clear_changes();
        t.write("^[[2;1Ha\r\nb\r\nc\r\nd");
        MOKA_CHECK_EQUAL(context, t.row(0), "top");
        MOKA_CHECK_EQUAL(context, t.row(1), "c");
        MOKA_CHECK_EQUAL(context, t.row(2), "d");
        MOKA_CHECK_EQUAL(context, t.row(3), "bottom");
        MOKA_CHECK_EQUAL(context, t.screen.pending_scroll(), 0);
        MOKA_CHECK_EQUAL(context, static_cast<long long>(t.screen.changed_rows()), 0b0110);
        t.write("^[[2;1H^[M");
        MOKA_CHECK_EQUAL(context, t.row(1), "");
        MOKA_CHECK_EQUAL(context, t.row(2), "c");
        t.write("^[[r^[[4;1H\n");
        MOKA_CHECK_EQUAL(context, t.row(0), "");
        MOKA_CHECK_EQUAL(context, t.row(2), "bottom");
    }

    context.set_case("screen: SGR");
    {
        moka::vt::test::p::terminal t{10, 4};
        t.write("^[[1;31;44mA^[[0mB^[[3;4;7;8mC^[[22;23;24;27;28mD");
        const moka::vt::style a = t.screen.cell(0, 0).style;
        MOKA_CHECK(context, a.bold && !a.dim && a.foreground == 1 && a.background == 4);
        MOKA_CHECK(context, t.screen.cell(0, 1).style == moka::vt::style{});
        const moka::vt::style c = t.screen.cell(0, 2).style;
        MOKA_CHECK(context, c.italic && c.underlined && c.inverse && c.hidden);
        MOKA_CHECK(context, t.screen.cell(0, 3).style == moka::vt::style{});
        t.write("^[[38;5;196mE^[[38;5;3mF^[[48;5;232mG");
        t.write("^[[38;2;250;250;250mH^[[95;105mI^[[39;49mJ");
        MOKA_CHECK_EQUAL(context, t.screen.cell(0, 4).style.foreground, 1);
        MOKA_CHECK_EQUAL(context, t.screen.cell(0, 5).style.foreground, 3);
        MOKA_CHECK_EQUAL(context, t.screen.cell(0, 6).style.background, 0);
        MOKA_CHECK_EQUAL(context, t.screen.cell(0, 7).style.foreground, 15);
        MOKA_CHECK_EQUAL(context, t.screen.cell(0, 8).style.foreground, 13);
        MOKA_CHECK_EQUAL(context, t.screen.cell(0, 8).style.background, 13);
        MOKA_CHECK(context, t.screen.cell(0, 9).style == moka::vt::style{});
    }

    context.set_case("screen: SGR keeps the pending wrap");
    {
        moka::vt::test::p::terminal t{10, 4};
        t.write("012345678^[[31m9^[[32m");
        MOKA_CHECK(context, t.screen.is_wrap_pending());
        MOKA_CHECK_EQUAL(context, t.screen.cursor_column(), 9);
        t.write("X");
        MOKA_CHECK(context, !t.screen.is_wrap_pending());
        MOKA_CHECK_EQUAL(context, t.row(0), "0123456789");
        MOKA_CHECK_EQUAL(context, t.row(1), "X");
        MOKA_CHECK_EQUAL(context, t.screen.cell(1, 0).style.foreground, 2);
    }

    context.set_case("screen: private and intermediate sequences are skipped");
    {
        moka::vt::test::p::terminal t{10, 4};
        t.write("^[[>4;2mA^[[2 qB^[(BC");
        MOKA_CHECK_EQUAL(context, t.row(0), "ABC");
        MOKA_CHECK(context, t.screen.cell(0, 0).style == moka::vt::style{});
    }

    context.set_case("screen: save and restore cursor");
    {
        moka::vt::test::p::terminal t{10, 4};
        t.write("ab^[7^[[3;3H^[[31mX^[8Y");
        MOKA_CHECK_EQUAL(context, t.row(0), "abY");
        MOKA_CHECK(context, t.screen.cell(0, 2).style == moka::vt::style{});
        t.write("^[[s^[[4;4H^[[uZ");
        MOKA_CHECK_EQUAL(context, t.row(0), "abYZ");
    }

    context.set_case("screen: alternate screen");
    {
        moka::vt::test::p::terminal t{10, 4};
        t.write("main^[[2;3r^[[1;5H^[[?1049h");
        MOKA_CHECK(context, t.screen.is_alternate());
        MOKA_CHECK_EQUAL(context, t.row(0), "");
        t.write("^[[Halt^[[?25l");
        MOKA_CHECK_EQUAL(context, t.row(0), "alt");
        t.screen.clear_changes();
        t.write("^[[?1049l");
        MOKA_CHECK(context, !t.screen.is_alternate());
        MOKA_CHECK_EQUAL(context, t.row(0), "main");
        MOKA_CHECK_EQUAL(context, t.screen.cursor_row(), 0);
        MOKA_CHECK_EQUAL(context, t.screen.cursor_column(), 4);
        MOKA_CHECK(context, !t.screen.is_cursor_visible());
        MOKA_CHECK_EQUAL(context, static_cast<long long>(t.screen.changed_rows()), 0b1111);
        t.write("^[[?1049l");
        MOKA_CHECK_EQUAL(context, t.row(0), "main");
    }

    context.set_case("screen: mouse modes");
    {
        moka::vt::test::p::terminal t{10, 4};
        MOKA_CHECK(context,
                   t.screen.mouse_tracking() == moka::vt::screen::mouse_tracking_mode::off);
        MOKA_CHECK(context, !t.screen.is_sgr_mouse());
        t.write("^[[?1002h^[[?1006h");
        MOKA_CHECK(context,
                   t.screen.mouse_tracking() == moka::vt::screen::mouse_tracking_mode::drag);
        MOKA_CHECK(context, t.screen.is_sgr_mouse());
        t.write("^[[?1003h");
        MOKA_CHECK(context,
                   t.screen.mouse_tracking() == moka::vt::screen::mouse_tracking_mode::motion);
        t.write("^[[?1000h");
        MOKA_CHECK(context,
                   t.screen.mouse_tracking() == moka::vt::screen::mouse_tracking_mode::buttons);
        t.write("^[[?1000l");
        MOKA_CHECK(context,
                   t.screen.mouse_tracking() == moka::vt::screen::mouse_tracking_mode::off);
        MOKA_CHECK(context, t.screen.is_sgr_mouse());
        t.write("^[[?1006l^[[?1002h^[c");
        MOKA_CHECK(context,
                   t.screen.mouse_tracking() == moka::vt::screen::mouse_tracking_mode::off);
        MOKA_CHECK(context, !t.screen.is_sgr_mouse());
    }

    context.set_case("screen: bell and reset");
    {
        moka::vt::test::p::terminal t{10, 4};
        MOKA_CHECK(context, !t.screen.take_bell());
        t.write("x\a");
        MOKA_CHECK(context, t.screen.take_bell());
        MOKA_CHECK(context, !t.screen.take_bell());
        t.write("^[[31m^[[?1049h^[c");
        MOKA_CHECK(context, !t.screen.is_alternate());
        MOKA_CHECK_EQUAL(context, t.row(0), "");
        t.write("y");
        MOKA_CHECK(context, t.screen.cell(0, 0).style == moka::vt::style{});
    }

    context.set_case("screen: history");
    {
        moka::vt::test::p::terminal t{10, 4};
        t.write("1\r\n2\r\n3\r\n4\r\n5\r\n6");
        MOKA_CHECK_EQUAL(context, t.screen.scrollback().rows(), 2);
        MOKA_CHECK_EQUAL(context, t.view_row(0), "3");
        t.screen.clear_changes();
        t.screen.scroll_view(1);
        MOKA_CHECK_EQUAL(context, t.screen.view_offset(), 1);
        MOKA_CHECK_EQUAL(context, t.view_row(0), "2");
        MOKA_CHECK_EQUAL(context, t.view_row(1), "3");
        MOKA_CHECK_EQUAL(context, t.view_row(3), "5");
        MOKA_CHECK_EQUAL(context, static_cast<long long>(t.screen.changed_rows()), 0b1111);
        t.screen.scroll_view(10);
        MOKA_CHECK_EQUAL(context, t.screen.view_offset(), 2);
        MOKA_CHECK_EQUAL(context, t.view_row(0), "1");
        MOKA_CHECK_EQUAL(context, t.view_row(1), "2");
        t.screen.scroll_view(-1);
        MOKA_CHECK_EQUAL(context, t.screen.view_offset(), 1);
        t.write("x");
        MOKA_CHECK_EQUAL(context, t.screen.view_offset(), 0);
        MOKA_CHECK_EQUAL(context, t.view_row(3), "6x");
    }

    context.set_case("screen: what stays out of the history");
    {
        moka::vt::test::p::terminal t{10, 4};
        t.write("1\r\n2\r\n3\r\n4^[[1;1H^[[M^[[2;4r^[[4;1H\n\n");
        MOKA_CHECK_EQUAL(context, t.screen.scrollback().rows(), 0);
        t.write("^[[r^[[?1049h^[[4;1H\n\n\n");
        MOKA_CHECK_EQUAL(context, t.screen.scrollback().rows(), 0);
        t.screen.scroll_view(1);
        MOKA_CHECK_EQUAL(context, t.screen.view_offset(), 0);
        t.write("^[[?1049l^[[4;1H\nz");
        MOKA_CHECK_EQUAL(context, t.screen.scrollback().rows(), 1);
        t.write("^[[3J");
        MOKA_CHECK_EQUAL(context, t.screen.scrollback().rows(), 0);
        MOKA_CHECK_EQUAL(context, t.row(3), "z");
    }
}
