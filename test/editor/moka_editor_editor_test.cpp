/**
 * @file moka_editor_editor_test.cpp
 * @brief Проверки полноэкранного редактора moka::editor::editor: вывод проверяется на экране
 *        moka::vt::screen.
 */

#include "moka_editor_tests.h"

#include "moka_editor_config.h"
#include "moka_editor_dictionary.h"
#include "moka_editor_editor.h"
#include "moka_editor_messages.h"
#include "moka_editor_position.h"
#include "moka_editor_theme.h"
#include "moka_vt_input_parser.h"
#include "moka_vt_key_event.h"
#include "moka_vt_mouse_event.h"
#include "moka_vt_parser.h"
#include "moka_vt_screen.h"
#include "moka_vt_tests.h"
#include "moka_vt_utf8.h"
#include "moka_vt_writer.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>


namespace moka::editor::test::p
{

/**
 * @brief Экран с разборщиком — получатель вывода редактора.
 */
class editor_screen : public moka::vt::writer
{

public:

    editor_screen(int columns, int rows);

    void write(std::string_view bytes) override;
    std::string row(int row) const;
    std::string inverse(int row) const;

    /** @brief Экран, на котором видно, что вывел редактор. */
    moka::vt::screen screen;

    /** @brief Разборщик, исполнитель которого — @c screen. */
    moka::vt::parser parser;

    /** @brief Сколько звонков (BEL) вывел редактор. */
    int bells;

    /** @brief Всё, что вывел редактор; проверка очищает его, чтобы видеть, что выведено потом. */
    std::string output;
};

/** @brief Тексты редактора для проверок: короткие, чтобы их было легко узнать на экране. */
constexpr moka::editor::messages MESSAGES{
    .hint = "HINT", .modified = "*", .quit_question = "Save? Y/N/Esc", .too_long = "Too long"};

/** @brief Тема для проверок: цвета, которые легко узнать в знакоместах экрана. */
constexpr moka::editor::theme THEME{
    .comment = "\x1b[36m", .keyword = "\x1b[93m", .name = "\x1b[97m", .unknown = "\x1b[4m"};

/**
 * @brief Словарь для проверок экрана: несколько слов ff.
 */
class small_dictionary : public moka::editor::dictionary
{

public:

    /**
     * @brief Говорит, что за слово: @c : и @c dup — слова, @c ; и @c if — немедленного
     *        исполнения, остальные неизвестны.
     * @param name Имя.
     * @return Что за слово.
     */
    moka::editor::dictionary::word_kind find(std::string_view name) override
    {
        if (name == ":" || name == "dup")
            return moka::editor::dictionary::word_kind::word;
        if (name == ";" || name == "if")
            return moka::editor::dictionary::word_kind::immediate;
        return moka::editor::dictionary::word_kind::unknown;
    }
};

/**
 * @brief Набирает клавиши: байты идут через разборщик ввода, каждое событие — в редактор;
 *        потом редактор рисует экран.
 *
 * Отчёты мыши SGR (<tt>^[[<0;5;3M</tt>) становятся событиями мыши. ESC в
 * конце текста — клавиша Esc: разборщик не дождался продолжения.
 *
 * @param editor Редактор.
 * @param text Байты, как от терминала; @c ^[ — ESC (moka::vt::test::caret()).
 * @return Чем кончилась обработка последнего события.
 */
moka::editor::editor::result type_keys(moka::editor::editor &editor, std::string_view text)
{
    moka::vt::input_parser parser;
    moka::editor::editor::result result = moka::editor::editor::result::editing;
    for (const char byte : moka::vt::test::caret(text))
    {
        if (const std::optional<moka::vt::key_event> key =
                parser.feed(static_cast<std::uint8_t>(byte)))
            result = editor.feed(*key);
        if (const std::optional<moka::vt::mouse_event> mouse = parser.take_mouse())
            result = editor.feed(*mouse);
    }
    if (parser.is_pending())
    {
        if (const std::optional<moka::vt::key_event> key = parser.time_out())
            result = editor.feed(*key);
    }
    editor.draw();
    return result;
}

/**
 * @brief Собирает строку окна за концом текста: знаки ░ во всю ширину экрана.
 * @param columns Ширина экрана.
 * @return Текст строки.
 */
std::string filler(int columns)
{
    std::string text;
    for (int i = 0; i < columns; ++i)
        text.append("░");
    return text;
}

/**
 * @brief Собирает строку заголовка, как её показывает экран без пробелов в конце.
 * @param left Начало: имя слова.
 * @param right Конец: признак изменений и место курсора.
 * @param columns Ширина экрана.
 * @return Текст строки.
 */
std::string title(std::string_view left, std::string_view right, int columns)
{
    const int room = columns - moka::vt::utf8::length(right) - 1;
    std::string text{" "};
    text.append(left);
    text.append(static_cast<std::size_t>(room - 1 - moka::vt::utf8::length(left)), ' ');
    text.append(right);
    return text;
}

}


/**
 * @brief Создаёт экран и разборщик.
 * @param columns Число столбцов.
 * @param rows Число строк.
 */
moka::editor::test::p::editor_screen::editor_screen(int columns, int rows)
    : screen{columns, rows}
    , parser{screen}
    , bells{0}
    , output{}
{
}

/**
 * @brief Принимает вывод редактора: запоминает его, считает звонки и отдаёт байты разборщику.
 * @param bytes Байты потока вывода.
 */
void moka::editor::test::p::editor_screen::write(std::string_view bytes)
{
    for (const char byte : bytes)
    {
        if (byte == '\a')
            ++bells;
    }
    output.append(bytes);
    parser.feed(bytes);
}

/**
 * @brief Возвращает текст строки экрана без пробелов в конце.
 * @param row Строка, с 0.
 * @return Текст в UTF-8.
 */
std::string moka::editor::test::p::editor_screen::row(int row) const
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
 * @brief Возвращает, какие знакоместа строки в инверсии: «#» — в инверсии, «.» — нет.
 * @param row Строка, с 0.
 * @return По знаку на столбец, без «.» в конце.
 */
std::string moka::editor::test::p::editor_screen::inverse(int row) const
{
    std::string marks;
    for (int column = 0; column < screen.columns(); ++column)
        marks.push_back(screen.cell(row, column).style.inverse ? '#' : '.');
    marks.erase(marks.find_last_not_of('.') + 1);
    return marks;
}


/**
 * @brief Проверяет полноэкранный редактор.
 * @param context Счёт проверок.
 */
void moka::editor::test::editor_tests(moka::test::context &context)
{
    context.set_case("editor screen");
    {
        moka::editor::test::p::editor_screen out{30, 8};
        std::string clipboard;
        moka::editor::editor editor{out, moka::editor::test::p::MESSAGES, clipboard};
        editor.start("sq", ": sq\n    dup *\n;", moka::editor::position{}, 30, 8);
        editor.draw();
        MOKA_CHECK(context, out.screen.is_alternate());
        MOKA_CHECK_EQUAL(context, out.row(0), moka::editor::test::p::title("sq", "1:1", 30));
        MOKA_CHECK_EQUAL(context, out.inverse(0), std::string(30, '#'));
        MOKA_CHECK_EQUAL(context, out.row(1), std::string{": sq"});
        MOKA_CHECK_EQUAL(context, out.row(2), std::string{"    dup *"});
        MOKA_CHECK_EQUAL(context, out.row(3), std::string{";"});
        MOKA_CHECK_EQUAL(context, out.row(4), moka::editor::test::p::filler(30));
        MOKA_CHECK_EQUAL(context, out.inverse(4), std::string{});
        MOKA_CHECK_EQUAL(context, out.row(6), moka::editor::test::p::filler(30));
        MOKA_CHECK_EQUAL(context, out.row(7), std::string{" HINT"});
        MOKA_CHECK_EQUAL(context, out.inverse(7), std::string(30, '#'));
        MOKA_CHECK_EQUAL(context, out.screen.cursor_row(), 1);
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 0);
        MOKA_CHECK(context, !editor.is_modified());
        editor.stop();
        MOKA_CHECK(context, !out.screen.is_alternate());
    }

    context.set_case("editor typing and Enter");
    {
        moka::editor::test::p::editor_screen out{30, 8};
        std::string clipboard;
        moka::editor::editor editor{out, moka::editor::test::p::MESSAGES, clipboard};
        editor.start("sq", ": sq\n    dup *\n;", moka::editor::position{}, 30, 8);
        editor.draw();
        moka::editor::test::p::type_keys(editor, "^[[B^[[F\rdrop");
        MOKA_CHECK_EQUAL(context, std::string{editor.text()},
                         std::string{": sq\n    dup *\n    drop\n;"});
        MOKA_CHECK_EQUAL(context, out.row(3), std::string{"    drop"});
        MOKA_CHECK_EQUAL(context, out.row(4), std::string{";"});
        MOKA_CHECK_EQUAL(context, out.row(0), moka::editor::test::p::title("sq", "*  3:9", 30));
        MOKA_CHECK_EQUAL(context, out.screen.cursor_row(), 3);
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 8);
        MOKA_CHECK(context, editor.is_modified());
        // Enter внутри отступа не удваивает его.
        moka::editor::test::p::type_keys(editor, "^[[H^[[C^[[C\r");
        MOKA_CHECK_EQUAL(context, std::string{editor.text()},
                         std::string{": sq\n    dup *\n  \n    drop\n;"});
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 2);
    }

    context.set_case("editor draws changed rows only");
    {
        moka::editor::test::p::editor_screen out{30, 8};
        std::string clipboard;
        moka::editor::editor editor{out, moka::editor::test::p::MESSAGES, clipboard};
        editor.start("w", "one\ntwo\nthree", moka::editor::position{}, 30, 8);
        editor.draw();
        out.output.clear();
        moka::editor::test::p::type_keys(editor, "^[[Bx");
        MOKA_CHECK_EQUAL(context, out.row(2), std::string{"xtwo"});
        // Заголовок (место курсора и признак изменений) и правленая строка.
        MOKA_CHECK(context, out.output.find("\x1b[1;1H") != std::string::npos);
        MOKA_CHECK(context, out.output.find("\x1b[3;1Hxtwo") != std::string::npos);
        MOKA_CHECK(context, out.output.find("\x1b[2;1H") == std::string::npos);
        MOKA_CHECK(context, out.output.find("\x1b[4;1H") == std::string::npos);
        MOKA_CHECK(context, out.output.find("\x1b[8;1H") == std::string::npos);
        out.output.clear();
        editor.draw();
        MOKA_CHECK(context, out.output.find("\x1b[1;1H") == std::string::npos);
        MOKA_CHECK(context, out.output.find("\x1b[3;1H") == std::string::npos);
    }

    context.set_case("editor erasing joins lines");
    {
        moka::editor::test::p::editor_screen out{30, 8};
        std::string clipboard;
        moka::editor::editor editor{out, moka::editor::test::p::MESSAGES, clipboard};
        editor.start("w", "ab\ncd", moka::editor::position{}, 30, 8);
        moka::editor::test::p::type_keys(editor, "^[[B\x7f");
        MOKA_CHECK_EQUAL(context, std::string{editor.text()}, std::string{"abcd"});
        MOKA_CHECK_EQUAL(context, out.row(1), std::string{"abcd"});
        MOKA_CHECK_EQUAL(context, out.row(2), moka::editor::test::p::filler(30));
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 2);
        moka::editor::test::p::type_keys(editor, "^[[3~");
        MOKA_CHECK_EQUAL(context, std::string{editor.text()}, std::string{"abd"});
        moka::editor::test::p::type_keys(editor, "^[[F^[[3~\x04");
        MOKA_CHECK_EQUAL(context, std::string{editor.text()}, std::string{"abd"});
        // Отмена — по шагу на Delete и на Backspace.
        moka::editor::test::p::type_keys(editor, "\x1a");
        MOKA_CHECK_EQUAL(context, std::string{editor.text()}, std::string{"abcd"});
        moka::editor::test::p::type_keys(editor, "\x1a");
        MOKA_CHECK_EQUAL(context, std::string{editor.text()}, std::string{"ab\ncd"});
        MOKA_CHECK_EQUAL(context, out.screen.cursor_row(), 2);
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 0);
        MOKA_CHECK(context, !editor.is_modified());
    }

    context.set_case("editor lines up and down");
    {
        moka::editor::test::p::editor_screen out{30, 8};
        std::string clipboard;
        moka::editor::editor editor{out, moka::editor::test::p::MESSAGES, clipboard};
        editor.start("w", "abcdef\nab\nabcdef", moka::editor::position{}, 30, 8);
        moka::editor::test::p::type_keys(editor, "^[[F^[[B");
        MOKA_CHECK_EQUAL(context, out.screen.cursor_row(), 2);
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 2);
        moka::editor::test::p::type_keys(editor, "\x0e");
        MOKA_CHECK_EQUAL(context, out.screen.cursor_row(), 3);
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 6);
        moka::editor::test::p::type_keys(editor, "^[[B");
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 6);
        moka::editor::test::p::type_keys(editor, "^[[A\x10");
        MOKA_CHECK_EQUAL(context, out.screen.cursor_row(), 1);
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 6);
        moka::editor::test::p::type_keys(editor, "^[[A");
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 0);
        moka::editor::test::p::type_keys(editor, "^[[1;5F");
        MOKA_CHECK_EQUAL(context, out.screen.cursor_row(), 3);
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 6);
        moka::editor::test::p::type_keys(editor, "^[[1;5H^[[1;5C^[[1;5C^[[1;5C");
        MOKA_CHECK_EQUAL(context, out.screen.cursor_row(), 3);
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 6);
        moka::editor::test::p::type_keys(editor, "^[b");
        MOKA_CHECK_EQUAL(context, out.screen.cursor_row(), 3);
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 0);
    }

    context.set_case("editor selection and clipboard");
    {
        moka::editor::test::p::editor_screen out{30, 8};
        std::string clipboard;
        moka::editor::editor editor{out, moka::editor::test::p::MESSAGES, clipboard};
        editor.start("w", "dup swap\nover", moka::editor::position{}, 30, 8);
        moka::editor::test::p::type_keys(editor, "^[[1;2C^[[1;2C^[[1;2C");
        MOKA_CHECK_EQUAL(context, out.inverse(1), std::string{"###"});
        moka::editor::test::p::type_keys(editor, "\x03^[[F ^[[1;5F\x16");
        MOKA_CHECK_EQUAL(context, clipboard, std::string{"dup"});
        MOKA_CHECK_EQUAL(context, std::string{editor.text()}, std::string{"dup swap \noverdup"});
        MOKA_CHECK_EQUAL(context, out.inverse(1), std::string{});
        // Выделение через перевод строки: он виден знакоместом за концом строки.
        moka::editor::test::p::type_keys(editor, "^[[1;5H^[[1;5C^[[C^[[1;2B^[[1;2F");
        MOKA_CHECK_EQUAL(context, out.inverse(1), std::string{"....######"});
        MOKA_CHECK_EQUAL(context, out.inverse(2), std::string{"#######"});
        moka::editor::test::p::type_keys(editor, "\x18");
        MOKA_CHECK_EQUAL(context, clipboard, std::string{"swap \noverdup"});
        MOKA_CHECK_EQUAL(context, std::string{editor.text()}, std::string{"dup "});
        // Отмена возвращает и текст, и выделение.
        moka::editor::test::p::type_keys(editor, "\x1a");
        MOKA_CHECK_EQUAL(context, std::string{editor.text()}, std::string{"dup swap \noverdup"});
        MOKA_CHECK_EQUAL(context, out.inverse(2), std::string{"#######"});
        // Знак вместо выделения, Backspace стирает выделение.
        moka::editor::test::p::type_keys(editor, "X");
        MOKA_CHECK_EQUAL(context, std::string{editor.text()}, std::string{"dup X"});
        moka::editor::test::p::type_keys(editor, "^[[D^[[1;2D\x7f");
        MOKA_CHECK_EQUAL(context, std::string{editor.text()}, std::string{"dupX"});
        // Без выделения копировать нечего.
        const int bells = out.bells;
        moka::editor::test::p::type_keys(editor, "\x03");
        MOKA_CHECK_EQUAL(context, out.bells, bells + 1);
    }

    context.set_case("editor kills");
    {
        moka::editor::test::p::editor_screen out{30, 8};
        std::string clipboard;
        moka::editor::editor editor{out, moka::editor::test::p::MESSAGES, clipboard};
        editor.start("w", "one\ntwo\nthree", moka::editor::position{}, 30, 8);
        moka::editor::test::p::type_keys(editor, "\x0b\x0b\x0b");
        MOKA_CHECK_EQUAL(context, std::string{editor.text()}, std::string{"\nthree"});
        MOKA_CHECK_EQUAL(context, clipboard, std::string{"one\ntwo"});
        moka::editor::test::p::type_keys(editor, "\x19");
        MOKA_CHECK_EQUAL(context, std::string{editor.text()}, std::string{"one\ntwo\nthree"});
        MOKA_CHECK_EQUAL(context, out.screen.cursor_row(), 2);
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 3);
        // Удалённое назад добавляется в начало буфера.
        moka::editor::test::p::type_keys(editor, "\x17\x17");
        MOKA_CHECK_EQUAL(context, std::string{editor.text()}, std::string{"\nthree"});
        MOKA_CHECK_EQUAL(context, clipboard, std::string{"one\ntwo"});
        moka::editor::test::p::type_keys(editor, "\x19^[[1;5F\x15");
        MOKA_CHECK_EQUAL(context, std::string{editor.text()}, std::string{"one\ntwo\n"});
        MOKA_CHECK_EQUAL(context, clipboard, std::string{"three"});
        moka::editor::test::p::type_keys(editor, "\x15");
        MOKA_CHECK_EQUAL(context, std::string{editor.text()}, std::string{"one\ntwo"});
        MOKA_CHECK_EQUAL(context, clipboard, std::string{"\nthree"});
        moka::editor::test::p::type_keys(editor, "^[[1;5H^[d^[d");
        MOKA_CHECK_EQUAL(context, std::string{editor.text()}, std::string{""});
        MOKA_CHECK_EQUAL(context, clipboard, std::string{"one\ntwo"});
    }

    context.set_case("editor undo and redo");
    {
        moka::editor::test::p::editor_screen out{30, 8};
        std::string clipboard;
        moka::editor::editor editor{out, moka::editor::test::p::MESSAGES, clipboard};
        editor.start("w", "", moka::editor::position{}, 30, 8);
        moka::editor::test::p::type_keys(editor, "dup swap");
        MOKA_CHECK_EQUAL(context, out.row(0), moka::editor::test::p::title("w", "*  1:9", 30));
        moka::editor::test::p::type_keys(editor, "\x1a");
        MOKA_CHECK_EQUAL(context, std::string{editor.text()}, std::string{});
        MOKA_CHECK_EQUAL(context, out.row(0), moka::editor::test::p::title("w", "1:1", 30));
        moka::editor::test::p::type_keys(editor, "^[z");
        MOKA_CHECK_EQUAL(context, std::string{editor.text()}, std::string{"dup swap"});
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 8);
        // Движение курсора закрывает шаг.
        moka::editor::test::p::type_keys(editor, "^[[D^[[CX");
        moka::editor::test::p::type_keys(editor, "\x1a");
        MOKA_CHECK_EQUAL(context, std::string{editor.text()}, std::string{"dup swap"});
        const int bells = out.bells;
        moka::editor::test::p::type_keys(editor, "\x1a\x1a");
        MOKA_CHECK_EQUAL(context, out.bells, bells + 1);
        MOKA_CHECK_EQUAL(context, std::string{editor.text()}, std::string{});
    }

    context.set_case("editor indent");
    {
        moka::editor::test::p::editor_screen out{30, 8};
        std::string clipboard;
        moka::editor::editor editor{out, moka::editor::test::p::MESSAGES, clipboard};
        editor.start("w", "ab\ncd\n\nef", moka::editor::position{}, 30, 8);
        moka::editor::test::p::type_keys(editor, "\t^[[C\t");
        MOKA_CHECK_EQUAL(context, std::string{editor.text()}, std::string{"    a   b\ncd\n\nef"});
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 8);
        moka::editor::test::p::type_keys(editor, "^[[Z");
        MOKA_CHECK_EQUAL(context, std::string{editor.text()}, std::string{"a   b\ncd\n\nef"});
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 4);
        // Строки выделения сдвигаются целиком, пустая — нет; строка, на
        // начале которой выделение кончается, тоже нет.
        moka::editor::test::p::type_keys(editor, "^[[1;5H^[[1;2B^[[1;2B^[[1;2B\t");
        MOKA_CHECK_EQUAL(context, std::string{editor.text()},
                         std::string{"    a   b\n    cd\n\nef"});
        MOKA_CHECK_EQUAL(context, out.inverse(1), std::string{"##########"});
        MOKA_CHECK_EQUAL(context, out.inverse(3), std::string{"#"});
        moka::editor::test::p::type_keys(editor, "^[[Z^[[Z");
        MOKA_CHECK_EQUAL(context, std::string{editor.text()}, std::string{"a   b\ncd\n\nef"});
        moka::editor::test::p::type_keys(editor, "\x1a");
        MOKA_CHECK_EQUAL(context, std::string{editor.text()},
                         std::string{"    a   b\n    cd\n\nef"});
    }

    context.set_case("editor long lines");
    {
        moka::editor::test::p::editor_screen out{20, 8};
        std::string clipboard;
        moka::editor::editor editor{out, moka::editor::test::p::MESSAGES, clipboard};
        editor.start("w", "0123456789abcdefghijKLMNO\nshort", moka::editor::position{}, 20, 8);
        editor.draw();
        MOKA_CHECK_EQUAL(context, out.row(1), std::string{"0123456789abcdefghi»"});
        moka::editor::test::p::type_keys(editor, "^[[F");
        MOKA_CHECK_EQUAL(context, out.row(1), std::string{"«bcdefghijKLMNO"});
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 15);
        moka::editor::test::p::type_keys(editor, "^[[B");
        MOKA_CHECK_EQUAL(context, out.row(1), std::string{"0123456789abcdefghi»"});
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 5);
        // Курсор у последнего столбца: строка сдвигается, а не прячет его под ».
        moka::editor::test::p::type_keys(editor, "^[[A^[[H");
        for (int i = 0; i < 19; ++i)
            moka::editor::test::p::type_keys(editor, "^[[C");
        MOKA_CHECK_EQUAL(context, out.row(1), std::string{"«bcdefghijKLMNO"});
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 9);
        moka::editor::test::p::type_keys(editor, "^[[D");
        MOKA_CHECK_EQUAL(context, out.row(1), std::string{"0123456789abcdefghi»"});
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 18);
    }

    context.set_case("editor scrolling");
    {
        moka::editor::test::p::editor_screen out{30, 8};
        std::string clipboard;
        moka::editor::editor editor{out, moka::editor::test::p::MESSAGES, clipboard};
        std::string text;
        for (int i = 1; i <= 20; ++i)
            text += "line " + std::to_string(i) + (i < 20 ? "\n" : "");
        editor.start("w", text, moka::editor::position{}, 30, 8);
        editor.draw();
        moka::editor::test::p::type_keys(editor, "^[[1;5F");
        MOKA_CHECK_EQUAL(context, out.row(1), std::string{"line 15"});
        MOKA_CHECK_EQUAL(context, out.row(6), std::string{"line 20"});
        MOKA_CHECK_EQUAL(context, out.screen.cursor_row(), 6);
        moka::editor::test::p::type_keys(editor, "^[[5~");
        MOKA_CHECK_EQUAL(context, out.row(1), std::string{"line 10"});
        MOKA_CHECK_EQUAL(context, out.row(6), std::string{"line 15"});
        MOKA_CHECK_EQUAL(context, out.screen.cursor_row(), 6);
        moka::editor::test::p::type_keys(editor, "^[[1;5H");
        MOKA_CHECK_EQUAL(context, out.row(1), std::string{"line 1"});
        // Шаг за нижний край окна прокручивает его на строку — сам
        // терминал: выводится только новая строка внизу окна.
        moka::editor::test::p::type_keys(editor, "^[[B^[[B^[[B^[[B^[[B");
        out.output.clear();
        moka::editor::test::p::type_keys(editor, "^[[B");
        MOKA_CHECK_EQUAL(context, out.row(1), std::string{"line 2"});
        MOKA_CHECK_EQUAL(context, out.row(6), std::string{"line 7"});
        MOKA_CHECK_EQUAL(context, out.row(7), std::string{" HINT"});
        MOKA_CHECK(context, out.output.find("\x1b[2;7r\x1b[1S\x1b[r") != std::string::npos);
        MOKA_CHECK(context, out.output.find("line 7") != std::string::npos);
        MOKA_CHECK(context, out.output.find("line 6") == std::string::npos);
        moka::editor::test::p::type_keys(editor, "^[[6~");
        MOKA_CHECK_EQUAL(context, out.row(1), std::string{"line 7"});
        MOKA_CHECK_EQUAL(context, out.row(6), std::string{"line 12"});
        MOKA_CHECK_EQUAL(context, out.screen.cursor_row(), 6);
        moka::editor::test::p::type_keys(editor, "^[[A^[[A^[[A^[[A^[[A^[[A^[[A");
        MOKA_CHECK_EQUAL(context, out.row(1), std::string{"line 5"});
        MOKA_CHECK_EQUAL(context, out.row(6), std::string{"line 10"});
        MOKA_CHECK_EQUAL(context, out.screen.cursor_row(), 1);
        // Ctrl+L рисует экран заново таким же.
        moka::editor::test::p::type_keys(editor, "\x0c");
        MOKA_CHECK_EQUAL(context, out.row(1), std::string{"line 5"});
        MOKA_CHECK_EQUAL(context, out.row(0), moka::editor::test::p::title("w", "5:1", 30));
    }

    context.set_case("editor quit question");
    {
        moka::editor::test::p::editor_screen out{30, 8};
        std::string clipboard;
        moka::editor::editor editor{out, moka::editor::test::p::MESSAGES, clipboard};
        editor.start("w", "x", moka::editor::position{}, 30, 8);
        MOKA_CHECK(context,
                   moka::editor::test::p::type_keys(editor, "^[")
                       == moka::editor::editor::result::quit);
        moka::editor::test::p::type_keys(editor, "a");
        MOKA_CHECK(context,
                   moka::editor::test::p::type_keys(editor, "^[")
                       == moka::editor::editor::result::editing);
        MOKA_CHECK_EQUAL(context, out.row(7), std::string{" Save? Y/N/Esc"});
        const int bells = out.bells;
        MOKA_CHECK(context,
                   moka::editor::test::p::type_keys(editor, "q")
                       == moka::editor::editor::result::editing);
        MOKA_CHECK_EQUAL(context, out.bells, bells + 1);
        MOKA_CHECK_EQUAL(context, std::string{editor.text()}, std::string{"ax"});
        MOKA_CHECK(context,
                   moka::editor::test::p::type_keys(editor, "^[")
                       == moka::editor::editor::result::editing);
        MOKA_CHECK_EQUAL(context, out.row(7), std::string{" HINT"});
        MOKA_CHECK(context,
                   moka::editor::test::p::type_keys(editor, "^[n")
                       == moka::editor::editor::result::editing);
        MOKA_CHECK(context,
                   moka::editor::test::p::type_keys(editor, "^[")
                       == moka::editor::editor::result::editing);
        MOKA_CHECK(context,
                   moka::editor::test::p::type_keys(editor, "n")
                       == moka::editor::editor::result::quit);
        moka::editor::test::p::type_keys(editor, "^[");
        MOKA_CHECK(context,
                   moka::editor::test::p::type_keys(editor, "Y")
                       == moka::editor::editor::result::save_and_quit);
    }

    context.set_case("editor save and messages");
    {
        moka::editor::test::p::editor_screen out{30, 8};
        std::string clipboard;
        moka::editor::editor editor{out, moka::editor::test::p::MESSAGES, clipboard};
        editor.start("w", ": w\n    1 2 +\n;", moka::editor::position{}, 30, 8);
        moka::editor::test::p::type_keys(editor, "X");
        MOKA_CHECK(context,
                   moka::editor::test::p::type_keys(editor, "\x13")
                       == moka::editor::editor::result::save);
        MOKA_CHECK(context,
                   moka::editor::test::p::type_keys(editor, "^[OQ")
                       == moka::editor::editor::result::save);
        editor.mark_saved("Saved.");
        editor.draw();
        MOKA_CHECK(context, !editor.is_modified());
        MOKA_CHECK_EQUAL(context, out.row(0), moka::editor::test::p::title("w", "1:2", 30));
        MOKA_CHECK_EQUAL(context, out.row(7), std::string{" Saved."});
        // Сообщение остаётся при движении курсора и пропадает при правке.
        moka::editor::test::p::type_keys(editor, "^[[C");
        MOKA_CHECK_EQUAL(context, out.row(7), std::string{" Saved."});
        moka::editor::test::p::type_keys(editor, "\x7f");
        MOKA_CHECK_EQUAL(context, out.row(7), std::string{" HINT"});

        // Длинная ошибка занимает несколько строк, и текст уступает их ей.
        editor.show_error("'nosuch' undefined: the word is not in the dictionary.",
                          moka::editor::position{1, 8});
        editor.draw();
        MOKA_CHECK_EQUAL(context, out.row(6), std::string{" 'nosuch' undefined: the word"});
        MOKA_CHECK_EQUAL(context, out.row(7), std::string{" is not in the dictionary."});
        MOKA_CHECK_EQUAL(context, out.inverse(6), std::string(30, '#'));
        MOKA_CHECK_EQUAL(context, out.screen.cursor_row(), 2);
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 8);
        moka::editor::test::p::type_keys(editor, "a");
        MOKA_CHECK_EQUAL(context, out.row(6), moka::editor::test::p::filler(30));
        MOKA_CHECK_EQUAL(context, out.inverse(6), std::string{});
        MOKA_CHECK_EQUAL(context, out.row(7), std::string{" HINT"});

        // Вопрос вызывающего.
        editor.ask("Lose it? Y/N");
        editor.draw();
        MOKA_CHECK_EQUAL(context, out.row(7), std::string{" Lose it? Y/N"});
        MOKA_CHECK(context,
                   moka::editor::test::p::type_keys(editor, "n")
                       == moka::editor::editor::result::editing);
        MOKA_CHECK_EQUAL(context, out.row(7), std::string{" HINT"});
        editor.ask("Lose it? Y/N");
        MOKA_CHECK(context,
                   moka::editor::test::p::type_keys(editor, "y")
                       == moka::editor::editor::result::confirmed);

        // Сообщение длиннее трёх строк обрезается.
        editor.show_message(std::string(200, 'z'));
        editor.draw();
        MOKA_CHECK_EQUAL(context, out.row(5), " " + std::string(29, 'z'));
        MOKA_CHECK_EQUAL(context, out.row(7), " " + std::string(28, 'z') + "»");
    }

    context.set_case("editor text limit");
    {
        moka::editor::test::p::editor_screen out{30, 8};
        std::string clipboard;
        moka::editor::editor editor{out, moka::editor::test::p::MESSAGES, clipboard};
        editor.start("w", std::string(moka::editor::MAX_TEXT_BYTES - 1, 'a'),
                     moka::editor::position{}, 30, 8);
        moka::editor::test::p::type_keys(editor, "b");
        MOKA_CHECK_EQUAL(context, static_cast<long long>(editor.text().size()),
                         static_cast<long long>(moka::editor::MAX_TEXT_BYTES));
        const int bells = out.bells;
        moka::editor::test::p::type_keys(editor, "c");
        MOKA_CHECK_EQUAL(context, out.bells, bells + 1);
        MOKA_CHECK_EQUAL(context, static_cast<long long>(editor.text().size()),
                         static_cast<long long>(moka::editor::MAX_TEXT_BYTES));
        MOKA_CHECK_EQUAL(context, out.row(7), std::string{" Too long"});
        MOKA_CHECK_EQUAL(context, std::string{editor.text().substr(0, 2)}, std::string{"ba"});
    }

    context.set_case("editor highlighting");
    {
        moka::editor::test::p::editor_screen out{30, 8};
        std::string clipboard;
        moka::editor::test::p::small_dictionary dictionary;
        moka::editor::editor editor{out, moka::editor::test::p::MESSAGES, clipboard};
        editor.set_dictionary(&dictionary);
        editor.set_theme(moka::editor::test::p::THEME);
        editor.start("w", ": w ( c ) dup nosuch ;", moka::editor::position{}, 30, 8);
        editor.draw();
        MOKA_CHECK_EQUAL(context, out.row(1), std::string{": w ( c ) dup nosuch ;"});
        const moka::vt::screen &screen = out.screen;
        MOKA_CHECK_EQUAL(context, screen.cell(1, 0).style.foreground, 11);
        MOKA_CHECK_EQUAL(context, screen.cell(1, 1).style.foreground, 7);
        MOKA_CHECK_EQUAL(context, screen.cell(1, 2).style.foreground, 15);
        MOKA_CHECK_EQUAL(context, screen.cell(1, 4).style.foreground, 6);
        MOKA_CHECK_EQUAL(context, screen.cell(1, 8).style.foreground, 6);
        MOKA_CHECK_EQUAL(context, screen.cell(1, 10).style.foreground, 7);
        MOKA_CHECK(context, !screen.cell(1, 10).style.underlined);
        MOKA_CHECK(context, screen.cell(1, 14).style.underlined);
        MOKA_CHECK(context, screen.cell(1, 19).style.underlined);
        MOKA_CHECK(context, !screen.cell(1, 20).style.underlined);
        MOKA_CHECK_EQUAL(context, screen.cell(1, 21).style.foreground, 11);
        // Выделение — инверсия поверх цвета роли.
        moka::editor::test::p::type_keys(editor, "^[[1;2C");
        MOKA_CHECK(context, screen.cell(1, 0).style.inverse);
        MOKA_CHECK_EQUAL(context, screen.cell(1, 0).style.foreground, 11);
        MOKA_CHECK(context, !screen.cell(1, 1).style.inverse);
        // Правка меняет роли: неизвестное слово, исправленное на известное.
        moka::editor::test::p::type_keys(editor, "^[[F^[[D^[[D\x17if");
        MOKA_CHECK_EQUAL(context, out.row(1), std::string{": w ( c ) dup if ;"});
        MOKA_CHECK_EQUAL(context, screen.cell(1, 14).style.foreground, 11);
        MOKA_CHECK(context, !screen.cell(1, 14).style.underlined);
        MOKA_CHECK_EQUAL(context, screen.cell(1, 17).style.foreground, 11);
    }

    context.set_case("editor mouse");
    {
        moka::editor::test::p::editor_screen out{30, 8};
        std::string clipboard;
        moka::editor::editor editor{out, moka::editor::test::p::MESSAGES, clipboard};
        editor.start("w", "dup swap\nover rot\n0123456789abcdefghijKLMNOPQRSTUVWXYZ",
                     moka::editor::position{}, 30, 8);
        editor.draw();
        // Отчёты мыши редактор просит у терминала, пока открыт.
        MOKA_CHECK(context,
                   out.screen.mouse_tracking() == moka::vt::screen::mouse_tracking_mode::drag);
        MOKA_CHECK(context, out.screen.is_sgr_mouse());

        // Щелчок ставит курсор; за концом строки — в её конец.
        moka::editor::test::p::type_keys(editor, "^[[<0;6;3M^[[<0;6;3m");
        MOKA_CHECK_EQUAL(context, out.screen.cursor_row(), 2);
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 5);
        MOKA_CHECK_EQUAL(context, out.inverse(2), std::string{});
        moka::editor::test::p::type_keys(editor, "^[[<0;20;2M^[[<0;20;2m");
        MOKA_CHECK_EQUAL(context, out.screen.cursor_row(), 1);
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 8);

        // Протяжка выделяет от места нажатия, Shift+щелчок тянет выделение.
        moka::editor::test::p::type_keys(editor, "^[[<0;6;3M^[[<32;5;2M^[[<0;5;2m");
        MOKA_CHECK_EQUAL(context, out.inverse(1), std::string{"....#####"});
        MOKA_CHECK_EQUAL(context, out.inverse(2), std::string{"#####"});
        moka::editor::test::p::type_keys(editor, "^[[<4;21;3M^[[<4;21;3m");
        MOKA_CHECK_EQUAL(context, out.inverse(1), std::string{});
        MOKA_CHECK_EQUAL(context, out.inverse(2), std::string{".....###"});
        moka::editor::test::p::type_keys(editor, "\x03");
        MOKA_CHECK_EQUAL(context, clipboard, std::string{"rot"});

        // Заголовок и сообщение щелчка не замечают; правая кнопка — тоже.
        moka::editor::test::p::type_keys(editor, "^[[<0;3;1M^[[<0;3;1m^[[<0;3;8M^[[<0;3;8m");
        moka::editor::test::p::type_keys(editor, "^[[<2;2;2M^[[<2;2;2m");
        MOKA_CHECK_EQUAL(context, out.screen.cursor_row(), 2);
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 8);
        MOKA_CHECK_EQUAL(context, out.inverse(2), std::string{".....###"});

        // Строка с курсором, сдвинутая вбок: щелчок — по сдвинутым знакам.
        // Курсор встаёт на «h» в третьем столбце, и строка — снова с начала.
        moka::editor::test::p::type_keys(editor, "^[[1;5F");
        MOKA_CHECK_EQUAL(context, out.row(3), std::string{"«ghijKLMNOPQRSTUVWXYZ"});
        moka::editor::test::p::type_keys(editor, "^[[<0;3;4M^[[<0;3;4m");
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 17);
        MOKA_CHECK_EQUAL(context, out.row(3), std::string{"0123456789abcdefghijKLMNOPQRS»"});

        // Пока ждёт ответа вопрос, мышь ничего не делает.
        moka::editor::test::p::type_keys(editor, "X^[");
        moka::editor::test::p::type_keys(editor, "^[[<0;2;2M^[[<0;2;2m");
        MOKA_CHECK_EQUAL(context, out.screen.cursor_row(), 3);
        MOKA_CHECK_EQUAL(context, out.row(7), std::string{" Save? Y/N/Esc"});
        editor.stop();
        MOKA_CHECK(context,
                   out.screen.mouse_tracking() == moka::vt::screen::mouse_tracking_mode::off);
        MOKA_CHECK(context, !out.screen.is_sgr_mouse());
    }

    context.set_case("editor mouse wheel and scrolling");
    {
        moka::editor::test::p::editor_screen out{30, 8};
        std::string clipboard;
        moka::editor::editor editor{out, moka::editor::test::p::MESSAGES, clipboard};
        std::string text;
        for (int i = 1; i <= 20; ++i)
            text += "line " + std::to_string(i) + (i < 20 ? "\n" : "");
        editor.start("w", text, moka::editor::position{}, 30, 8);
        editor.draw();
        // Колесо двигает окно и курсор вместе.
        moka::editor::test::p::type_keys(editor, "^[[<65;1;2M");
        MOKA_CHECK_EQUAL(context, out.row(1), std::string{"line 4"});
        MOKA_CHECK_EQUAL(context, out.screen.cursor_row(), 1);
        moka::editor::test::p::type_keys(editor, "^[[<65;1;2M^[[<64;1;2M");
        MOKA_CHECK_EQUAL(context, out.row(1), std::string{"line 4"});
        MOKA_CHECK_EQUAL(context, out.screen.cursor_row(), 1);
        moka::editor::test::p::type_keys(editor, "^[[<64;1;2M^[[<64;1;2M");
        MOKA_CHECK_EQUAL(context, out.row(1), std::string{"line 1"});
        MOKA_CHECK_EQUAL(context, out.screen.cursor_row(), 1);
        // Протяжка ниже окна прокручивает его на строку и выделяет.
        moka::editor::test::p::type_keys(editor, "^[[<0;1;7M^[[<32;3;8M");
        MOKA_CHECK_EQUAL(context, out.row(1), std::string{"line 2"});
        MOKA_CHECK_EQUAL(context, out.row(6), std::string{"line 7"});
        MOKA_CHECK_EQUAL(context, out.screen.cursor_row(), 6);
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 2);
        MOKA_CHECK_EQUAL(context, out.inverse(5), std::string{"#######"});
        MOKA_CHECK_EQUAL(context, out.inverse(6), std::string{"##"});
        moka::editor::test::p::type_keys(editor, "^[[<32;3;1M^[[<0;3;1m");
        MOKA_CHECK_EQUAL(context, out.row(1), std::string{"line 1"});
        MOKA_CHECK_EQUAL(context, out.screen.cursor_row(), 1);
    }

    context.set_case("editor UTF-8");
    {
        moka::editor::test::p::editor_screen out{30, 8};
        std::string clipboard;
        moka::editor::editor editor{out, moka::editor::test::p::MESSAGES, clipboard};
        editor.start("жук", "жук", moka::editor::position{}, 30, 8);
        moka::editor::test::p::type_keys(editor, "^[[F\x7f^[[Dё");
        MOKA_CHECK_EQUAL(context, std::string{editor.text()}, std::string{"жёу"});
        MOKA_CHECK_EQUAL(context, out.row(1), std::string{"жёу"});
        MOKA_CHECK_EQUAL(context, out.screen.cursor_column(), 2);
        MOKA_CHECK_EQUAL(context, out.row(0), moka::editor::test::p::title("жук", "*  1:3", 30));
    }
}
