/**
 * @file moka_vt_line_edit_test.cpp
 * @brief Проверки редактора строки moka::vt::line_edit: вывод проверяется на экране
 *        moka::vt::screen.
 */

#include "moka_vt_tests.h"

#include "moka_vt_config.h"
#include "moka_vt_input_parser.h"
#include "moka_vt_key_event.h"
#include "moka_vt_line_edit.h"
#include "moka_vt_line_history.h"
#include "moka_vt_parser.h"
#include "moka_vt_screen.h"
#include "moka_vt_utf8.h"
#include "moka_vt_word_source.h"
#include "moka_vt_writer.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>


namespace moka::vt::test::p
{

/**
 * @brief Экран с разборщиком — получатель вывода редактора строки.
 */
class edit_screen : public moka::vt::writer
{

public:

    edit_screen(int columns, int rows);

    void write(std::string_view bytes) override;
    std::string row(int row) const;

    /** @brief Экран, на котором видно, что вывел редактор. */
    moka::vt::screen screen;

    /** @brief Разборщик, исполнитель которого — @c screen. */
    moka::vt::parser parser;

    /** @brief Сколько звонков (BEL) вывел редактор. */
    int bells;
};

/** @brief Слова для проверки дополнения. */
constexpr std::string_view COMPLETION_WORDS[] = {"help", "hello", "history", "mode"};

/** @brief Источник слов для проверки дополнения: слова @c COMPLETION_WORDS. */
class completion_words : public moka::vt::word_source
{

public:

    /**
     * @brief Отдаёт слова @c COMPLETION_WORDS по порядку.
     * @param visit Вызывается для каждого слова.
     */
    void for_each_word(const std::function<void(std::string_view)> &visit) override
    {
        for (const std::string_view word : COMPLETION_WORDS)
            visit(word);
    }
};

/**
 * @brief Набирает клавиши: байты идут через разборщик ввода, каждое событие — в редактор.
 *
 * ESC в конце текста — клавиша Esc: разборщик не дождался продолжения.
 *
 * @param edit Редактор строки.
 * @param text Байты, как от терминала; @c ^[ — ESC (moka::vt::test::caret()).
 * @return Чем кончилась обработка последнего события.
 */
moka::vt::line_edit::result type_keys(moka::vt::line_edit &edit, std::string_view text)
{
    moka::vt::input_parser parser;
    moka::vt::line_edit::result result = moka::vt::line_edit::result::editing;
    for (const char byte : moka::vt::test::caret(text))
    {
        if (const std::optional<moka::vt::key_event> key =
                parser.feed(static_cast<std::uint8_t>(byte)))
            result = edit.feed(*key);
    }
    if (parser.is_pending())
    {
        if (const std::optional<moka::vt::key_event> key = parser.time_out())
            result = edit.feed(*key);
    }
    return result;
}

}


/**
 * @brief Создаёт экран и разборщик.
 * @param columns Число столбцов.
 * @param rows Число строк.
 */
moka::vt::test::p::edit_screen::edit_screen(int columns, int rows)
    : screen{columns, rows}
    , parser{screen}
    , bells{0}
{
}

/**
 * @brief Принимает вывод редактора: считает звонки и отдаёт байты разборщику.
 * @param bytes Байты потока вывода.
 */
void moka::vt::test::p::edit_screen::write(std::string_view bytes)
{
    for (const char byte : bytes)
    {
        if (byte == '\a')
            ++bells;
    }
    parser.feed(bytes);
}

/**
 * @brief Возвращает текст строки экрана без пробелов в конце.
 * @param row Строка, с 0.
 * @return Текст в UTF-8.
 */
std::string moka::vt::test::p::edit_screen::row(int row) const
{
    std::string text;
    for (int column = 0; column < screen.columns(); ++column)
    {
        std::array<char, moka::vt::utf8::MAX_BYTES> bytes{};
        const int count = moka::vt::utf8::encode(screen.cell(row, column).code_point, bytes);
        text.append(bytes.data(), static_cast<std::size_t>(count));
    }
    text.erase(text.find_last_not_of(' ') + 1);
    return text;
}


/**
 * @brief Проверяет редактор строки.
 * @param context Счёт проверок.
 */
void moka::vt::test::line_edit_tests(moka::test::context &context)
{
    context.set_case("typing and Enter");
    {
        moka::vt::test::p::edit_screen out{20, 6};
        moka::vt::line_history history{1024, 32};
        moka::vt::line_edit edit{out, history};
        edit.start("> ", 20);
        MOKA_CHECK_EQUAL(context, out.row(0), std::string{">"});
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 2);
        MOKA_CHECK(context,
                   moka::vt::test::p::type_keys(edit, "hello")
                       == moka::vt::line_edit::result::editing);
        MOKA_CHECK_EQUAL(context, out.row(0), std::string{"> hello"});
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 7);
        MOKA_CHECK(context,
                   moka::vt::test::p::type_keys(edit, "\r")
                       == moka::vt::line_edit::result::accepted);
        MOKA_CHECK_EQUAL(context, std::string{edit.line()}, std::string{"hello"});
        MOKA_CHECK_EQUAL(context, out.screen.cursor_row(), 1);
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 0);
    }

    context.set_case("cursor keys");
    {
        moka::vt::test::p::edit_screen out{20, 6};
        moka::vt::line_history history{1024, 32};
        moka::vt::line_edit edit{out, history};
        edit.start("> ", 20);
        moka::vt::test::p::type_keys(edit, "abc^[[D^[[DX");
        MOKA_CHECK_EQUAL(context, std::string{edit.line()}, std::string{"aXbc"});
        MOKA_CHECK_EQUAL(context, out.row(0), std::string{"> aXbc"});
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 4);
        moka::vt::test::p::type_keys(edit, "^[[H");
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 2);
        moka::vt::test::p::type_keys(edit, "^[[F");
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 6);
        moka::vt::test::p::type_keys(edit, "\x01");
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 2);
        moka::vt::test::p::type_keys(edit, "\x05\x02");
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 5);
        moka::vt::test::p::type_keys(edit, "\x06\x06");
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 6);
    }

    context.set_case("deleting");
    {
        moka::vt::test::p::edit_screen out{20, 6};
        moka::vt::line_history history{1024, 32};
        moka::vt::line_edit edit{out, history};
        edit.start("> ", 20);
        moka::vt::test::p::type_keys(edit, "abcd^[[D\x7f");
        MOKA_CHECK_EQUAL(context, std::string{edit.line()}, std::string{"abd"});
        MOKA_CHECK_EQUAL(context, out.row(0), std::string{"> abd"});
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 4);
        moka::vt::test::p::type_keys(edit, "^[[3~\x04");
        MOKA_CHECK_EQUAL(context, std::string{edit.line()}, std::string{"ab"});
        moka::vt::test::p::type_keys(edit, "\x01\x04\x08");
        MOKA_CHECK_EQUAL(context, std::string{edit.line()}, std::string{"b"});
        MOKA_CHECK_EQUAL(context, out.row(0), std::string{"> b"});
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 2);
    }

    context.set_case("words, kill and yank");
    {
        moka::vt::test::p::edit_screen out{40, 6};
        moka::vt::line_history history{1024, 32};
        moka::vt::line_edit edit{out, history};
        edit.start("> ", 40);
        moka::vt::test::p::type_keys(edit, "dup swap  over^[[1;5D");
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 12);
        moka::vt::test::p::type_keys(edit, "^[b");
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 6);
        moka::vt::test::p::type_keys(edit, "^[f");
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 10);
        moka::vt::test::p::type_keys(edit, "^[[1;5C");
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 16);
        moka::vt::test::p::type_keys(edit, "\x17");
        MOKA_CHECK_EQUAL(context, std::string{edit.line()}, std::string{"dup swap  "});
        moka::vt::test::p::type_keys(edit, "\x19");
        MOKA_CHECK_EQUAL(context, std::string{edit.line()}, std::string{"dup swap  over"});
        moka::vt::test::p::type_keys(edit, "\x01^[d");
        MOKA_CHECK_EQUAL(context, std::string{edit.line()}, std::string{" swap  over"});
        moka::vt::test::p::type_keys(edit, "\x0b");
        MOKA_CHECK_EQUAL(context, std::string{edit.line()}, std::string{});
        MOKA_CHECK_EQUAL(context, out.row(0), std::string{">"});
        moka::vt::test::p::type_keys(edit, "\x19");
        MOKA_CHECK_EQUAL(context, std::string{edit.line()}, std::string{" swap  over"});
        moka::vt::test::p::type_keys(edit, "\x15");
        MOKA_CHECK_EQUAL(context, std::string{edit.line()}, std::string{});
        moka::vt::test::p::type_keys(edit, "a b^[\x7f");
        MOKA_CHECK_EQUAL(context, std::string{edit.line()}, std::string{"a "});
    }

    context.set_case("UTF-8");
    {
        moka::vt::test::p::edit_screen out{20, 6};
        moka::vt::line_history history{1024, 32};
        moka::vt::line_edit edit{out, history};
        edit.start("> ", 20);
        moka::vt::test::p::type_keys(edit, "жук");
        MOKA_CHECK_EQUAL(context, out.row(0), std::string{"> жук"});
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 5);
        moka::vt::test::p::type_keys(edit, "^[[D\x7f");
        MOKA_CHECK_EQUAL(context, std::string{edit.line()}, std::string{"жк"});
        MOKA_CHECK_EQUAL(context, out.row(0), std::string{"> жк"});
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 3);
    }

    context.set_case("wrapping");
    {
        moka::vt::test::p::edit_screen out{10, 6};
        moka::vt::line_history history{1024, 32};
        moka::vt::line_edit edit{out, history};
        edit.start("> ", 10);
        moka::vt::test::p::type_keys(edit, "abcdefghijklmnopqrst");
        MOKA_CHECK_EQUAL(context, out.row(0), std::string{"> abcdefgh"});
        MOKA_CHECK_EQUAL(context, out.row(1), std::string{"ijklmnopqr"});
        MOKA_CHECK_EQUAL(context, out.row(2), std::string{"st"});
        MOKA_CHECK_EQUAL(context, out.screen.cursor_row(), 2);
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 2);
        moka::vt::test::p::type_keys(edit, "\x01X");
        MOKA_CHECK_EQUAL(context, out.row(0), std::string{"> Xabcdefg"});
        MOKA_CHECK_EQUAL(context, out.row(1), std::string{"hijklmnopq"});
        MOKA_CHECK_EQUAL(context, out.row(2), std::string{"rst"});
        MOKA_CHECK_EQUAL(context, out.screen.cursor_row(), 0);
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 3);
        moka::vt::test::p::type_keys(edit, "\x7f");
        MOKA_CHECK_EQUAL(context, out.row(2), std::string{"st"});
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 2);
        moka::vt::test::p::type_keys(edit, "\x05");
        MOKA_CHECK_EQUAL(context, out.screen.cursor_row(), 2);
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 2);
        moka::vt::test::p::type_keys(edit, "\x01\r");
        MOKA_CHECK_EQUAL(context, out.screen.cursor_row(), 3);
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 0);
        MOKA_CHECK_EQUAL(context, out.row(2), std::string{"st"});
    }

    context.set_case("wrapping: kill to the end");
    {
        moka::vt::test::p::edit_screen out{10, 6};
        moka::vt::line_history history{1024, 32};
        moka::vt::line_edit edit{out, history};
        edit.start("> ", 10);
        moka::vt::test::p::type_keys(edit, "abcdefghijklmnopqrst\x01\x0b");
        MOKA_CHECK_EQUAL(context, out.row(0), std::string{">"});
        MOKA_CHECK_EQUAL(context, out.row(1), std::string{});
        MOKA_CHECK_EQUAL(context, out.row(2), std::string{});
        MOKA_CHECK_EQUAL(context, out.screen.cursor_row(), 0);
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 2);
    }

    context.set_case("line ends at the right edge");
    {
        moka::vt::test::p::edit_screen out{10, 6};
        moka::vt::line_history history{1024, 32};
        moka::vt::line_edit edit{out, history};
        edit.start("> ", 10);
        moka::vt::test::p::type_keys(edit, "abcdefgh");
        MOKA_CHECK_EQUAL(context, out.row(0), std::string{"> abcdefgh"});
        MOKA_CHECK_EQUAL(context, out.screen.cursor_row(), 1);
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 0);
        moka::vt::test::p::type_keys(edit, "\x7f");
        MOKA_CHECK_EQUAL(context, out.row(0), std::string{"> abcdefg"});
        MOKA_CHECK_EQUAL(context, out.screen.cursor_row(), 0);
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 9);
        moka::vt::test::p::type_keys(edit, "h\r");
        MOKA_CHECK_EQUAL(context, std::string{edit.line()}, std::string{"abcdefgh"});
        MOKA_CHECK_EQUAL(context, out.screen.cursor_row(), 1);
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 0);
    }

    context.set_case("Ctrl+C");
    {
        moka::vt::test::p::edit_screen out{20, 6};
        moka::vt::line_history history{1024, 32};
        moka::vt::line_edit edit{out, history};
        edit.start("> ", 20);
        MOKA_CHECK(context,
                   moka::vt::test::p::type_keys(edit, "abc\x03")
                       == moka::vt::line_edit::result::cancelled);
        MOKA_CHECK_EQUAL(context, out.row(0), std::string{"> abc^C"});
        MOKA_CHECK_EQUAL(context, std::string{edit.line()}, std::string{});
        MOKA_CHECK_EQUAL(context, out.screen.cursor_row(), 1);
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 0);
    }

    context.set_case("history");
    {
        moka::vt::test::p::edit_screen out{20, 6};
        moka::vt::line_history history{1024, 32};
        history.add("first");
        history.add("second");
        moka::vt::line_edit edit{out, history};
        edit.start("> ", 20);
        moka::vt::test::p::type_keys(edit, "^[[A");
        MOKA_CHECK_EQUAL(context, out.row(0), std::string{"> second"});
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 8);
        moka::vt::test::p::type_keys(edit, "^[[A");
        MOKA_CHECK_EQUAL(context, out.row(0), std::string{"> first"});
        moka::vt::test::p::type_keys(edit, "^[[A");
        MOKA_CHECK_EQUAL(context, out.bells, 1);
        MOKA_CHECK_EQUAL(context, std::string{edit.line()}, std::string{"first"});
        moka::vt::test::p::type_keys(edit, "^[[B");
        MOKA_CHECK_EQUAL(context, std::string{edit.line()}, std::string{"second"});
        moka::vt::test::p::type_keys(edit, "^[[B");
        MOKA_CHECK_EQUAL(context, out.row(0), std::string{">"});
        moka::vt::test::p::type_keys(edit, "^[[B");
        MOKA_CHECK_EQUAL(context, out.bells, 2);
        moka::vt::test::p::type_keys(edit, "dra\x10");
        MOKA_CHECK_EQUAL(context, std::string{edit.line()}, std::string{"second"});
        moka::vt::test::p::type_keys(edit, "\x0e");
        MOKA_CHECK_EQUAL(context, std::string{edit.line()}, std::string{"dra"});
        MOKA_CHECK_EQUAL(context, out.row(0), std::string{"> dra"});
    }

    context.set_case("search");
    {
        // Экран шире приглашения неудачного поиска со строкой: 43 знака.
        moka::vt::test::p::edit_screen out{60, 6};
        moka::vt::line_history history{1024, 32};
        for (const std::string_view line : {"2 3 + .", ": sq dup * ;", "5 sq ."})
            history.add(line);
        moka::vt::line_edit edit{out, history};
        edit.start("> ", 60);
        moka::vt::test::p::type_keys(edit, "x\x12");
        MOKA_CHECK_EQUAL(context, out.row(0), std::string{"(reverse-i-search)`': x"});
        moka::vt::test::p::type_keys(edit, "sq");
        MOKA_CHECK_EQUAL(context, out.row(0), std::string{"(reverse-i-search)`sq': 5 sq ."});
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 26);
        moka::vt::test::p::type_keys(edit, "\x12");
        MOKA_CHECK_EQUAL(context, out.row(0), std::string{"(reverse-i-search)`sq': : sq dup * ;"});
        moka::vt::test::p::type_keys(edit, "\x12");
        MOKA_CHECK_EQUAL(context, out.bells, 1);
        MOKA_CHECK_EQUAL(context, out.row(0),
                         std::string{"(failed reverse-i-search)`sq': : sq dup * ;"});
        MOKA_CHECK(context,
                   moka::vt::test::p::type_keys(edit, "\r")
                       == moka::vt::line_edit::result::accepted);
        MOKA_CHECK_EQUAL(context, std::string{edit.line()}, std::string{": sq dup * ;"});
        MOKA_CHECK_EQUAL(context, out.row(0), std::string{"> : sq dup * ;"});
    }

    context.set_case("search: cancel");
    {
        moka::vt::test::p::edit_screen out{40, 6};
        moka::vt::line_history history{1024, 32};
        for (const std::string_view line : {"2 3 + .", ": sq dup * ;", "5 sq ."})
            history.add(line);
        moka::vt::line_edit edit{out, history};
        edit.start("> ", 40);
        moka::vt::test::p::type_keys(edit,
                                     "x\x12"
                                     "2 3");
        MOKA_CHECK_EQUAL(context, out.row(0), std::string{"(reverse-i-search)`2 3': 2 3 + ."});
        moka::vt::test::p::type_keys(edit, "\x07");
        MOKA_CHECK_EQUAL(context, std::string{edit.line()}, std::string{"x"});
        MOKA_CHECK_EQUAL(context, out.row(0), std::string{"> x"});
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 3);
        moka::vt::test::p::type_keys(edit,
                                     "\x12"
                                     "dup");
        moka::vt::test::p::type_keys(edit, "^[");
        MOKA_CHECK_EQUAL(context, std::string{edit.line()}, std::string{"x"});
        MOKA_CHECK_EQUAL(context, out.row(0), std::string{"> x"});
    }

    context.set_case("search: edit the match");
    {
        moka::vt::test::p::edit_screen out{40, 6};
        moka::vt::line_history history{1024, 32};
        for (const std::string_view line : {"2 3 + .", ": sq dup * ;", "5 sq ."})
            history.add(line);
        moka::vt::line_edit edit{out, history};
        edit.start("> ", 40);
        moka::vt::test::p::type_keys(edit,
                                     "\x12"
                                     "dup^[[C");
        MOKA_CHECK_EQUAL(context, std::string{edit.line()}, std::string{": sq dup * ;"});
        MOKA_CHECK_EQUAL(context, out.row(0), std::string{"> : sq dup * ;"});
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 8);
        moka::vt::test::p::type_keys(edit, "^[[B");
        MOKA_CHECK_EQUAL(context, std::string{edit.line()}, std::string{"5 sq ."});
        moka::vt::test::p::type_keys(edit, "^[[B");
        MOKA_CHECK_EQUAL(context, std::string{edit.line()}, std::string{});
    }

    context.set_case("completion");
    {
        moka::vt::test::p::edit_screen out{40, 6};
        moka::vt::line_history history{1024, 32};
        moka::vt::line_edit edit{out, history};
        moka::vt::test::p::completion_words words;
        edit.set_word_source(&words);
        for (const std::string_view keys : {"mo\t", "help mo\t", "hi\t", "mode\t"})
        {
            edit.start("> ", 40);
            moka::vt::test::p::type_keys(edit, keys);
            moka::vt::test::p::type_keys(edit, "\r");
        }
        MOKA_CHECK_EQUAL(context, out.row(0), std::string{"> mode"});
        MOKA_CHECK_EQUAL(context, out.row(1), std::string{"> help mode"});
        MOKA_CHECK_EQUAL(context, out.row(2), std::string{"> history"});
        MOKA_CHECK_EQUAL(context, out.row(3), std::string{"> mode"});
        MOKA_CHECK_EQUAL(context, std::string{edit.line()}, std::string{"mode "});
        MOKA_CHECK_EQUAL(context, out.bells, 0);
    }

    context.set_case("completion: common prefix and list");
    {
        moka::vt::test::p::edit_screen out{40, 6};
        moka::vt::line_history history{1024, 32};
        moka::vt::line_edit edit{out, history};
        moka::vt::test::p::completion_words words;
        edit.set_word_source(&words);
        edit.start("> ", 40);
        moka::vt::test::p::type_keys(edit, "HE\t");
        MOKA_CHECK_EQUAL(context, std::string{edit.line()}, std::string{"hel"});
        MOKA_CHECK_EQUAL(context, out.bells, 0);
        moka::vt::test::p::type_keys(edit, "\t");
        MOKA_CHECK_EQUAL(context, out.bells, 1);
        MOKA_CHECK_EQUAL(context, out.row(1), std::string{});
        moka::vt::test::p::type_keys(edit, "\t");
        MOKA_CHECK_EQUAL(context, out.row(0), std::string{"> hel"});
        MOKA_CHECK_EQUAL(context, out.row(1), std::string{"hello  help"});
        MOKA_CHECK_EQUAL(context, out.row(2), std::string{"> hel"});
        MOKA_CHECK_EQUAL(context, out.screen.cursor_row(), 2);
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 5);
        moka::vt::test::p::type_keys(edit, "\x15x\t");
        MOKA_CHECK_EQUAL(context, out.bells, 2);
        MOKA_CHECK_EQUAL(context, std::string{edit.line()}, std::string{"x"});
    }

    context.set_case("Ctrl+L");
    {
        moka::vt::test::p::edit_screen out{20, 6};
        moka::vt::line_history history{1024, 32};
        moka::vt::line_edit edit{out, history};
        out.write("junk\r\n");
        edit.start("> ", 20);
        moka::vt::test::p::type_keys(edit, "abc");
        MOKA_CHECK_EQUAL(context, out.row(1), std::string{"> abc"});
        moka::vt::test::p::type_keys(edit, "\x0c");
        MOKA_CHECK_EQUAL(context, out.row(0), std::string{"> abc"});
        MOKA_CHECK_EQUAL(context, out.row(1), std::string{});
        MOKA_CHECK_EQUAL(context, out.screen.cursor_row(), 0);
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 5);
    }

    context.set_case("full line");
    {
        moka::vt::test::p::edit_screen out{80, 8};
        moka::vt::line_history history{1024, 32};
        moka::vt::line_edit edit{out, history};
        edit.start("> ", 80);
        moka::vt::test::p::type_keys(edit, std::string(moka::vt::MAX_LINE_BYTES, 'x'));
        MOKA_CHECK_EQUAL(context, static_cast<long long>(edit.line().size()),
                         moka::vt::MAX_LINE_BYTES);
        MOKA_CHECK_EQUAL(context, out.bells, 0);
        moka::vt::test::p::type_keys(edit, "y");
        MOKA_CHECK_EQUAL(context, out.bells, 1);
        moka::vt::test::p::type_keys(edit, "\x7fж");
        MOKA_CHECK_EQUAL(context, out.bells, 2);
        moka::vt::test::p::type_keys(edit, "y");
        MOKA_CHECK_EQUAL(context, static_cast<long long>(edit.line().size()),
                         moka::vt::MAX_LINE_BYTES);
        MOKA_CHECK(context, edit.line().back() == 'y');
    }

    context.set_case("start after the caller's text");
    {
        moka::vt::test::p::edit_screen out{10, 6};
        moka::vt::line_history history{1024, 32};
        moka::vt::line_edit edit{out, history};
        out.write("Name? ");
        edit.start("", 10, out.screen.cursor_column());
        moka::vt::test::p::type_keys(edit, "Bob");
        MOKA_CHECK_EQUAL(context, out.row(0), std::string{"Name? Bob"});
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 9);
        moka::vt::test::p::type_keys(edit, "\x01");
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 6);
        moka::vt::test::p::type_keys(edit,
                                     "\x05"
                                     "ert");
        MOKA_CHECK_EQUAL(context, out.row(0), std::string{"Name? Bobe"});
        MOKA_CHECK_EQUAL(context, out.row(1), std::string{"rt"});
        MOKA_CHECK_EQUAL(context, out.screen.cursor_row(), 1);
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 2);
        moka::vt::test::p::type_keys(edit, "\x01\x0b");
        MOKA_CHECK_EQUAL(context, out.row(0), std::string{"Name?"});
        MOKA_CHECK_EQUAL(context, out.row(1), std::string{});
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 6);
        MOKA_CHECK(context,
                   moka::vt::test::p::type_keys(edit, "Al\r")
                       == moka::vt::line_edit::result::accepted);
        MOKA_CHECK_EQUAL(context, std::string{edit.line()}, std::string{"Al"});
        MOKA_CHECK_EQUAL(context, out.row(0), std::string{"Name? Al"});
        MOKA_CHECK_EQUAL(context, out.screen.cursor_row(), 1);
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 0);
    }

    context.set_case("prompt with colour");
    {
        moka::vt::test::p::edit_screen out{20, 6};
        moka::vt::line_history history{1024, 32};
        moka::vt::line_edit edit{out, history};
        edit.start("\x1b[93m>\x1b[0m ", 20);
        moka::vt::test::p::type_keys(edit, "a");
        MOKA_CHECK_EQUAL(context, out.row(0), std::string{"> a"});
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 3);
    }
}
