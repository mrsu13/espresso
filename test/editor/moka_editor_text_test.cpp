/**
 * @file moka_editor_text_test.cpp
 * @brief Проверки текста moka::editor::text и истории правок moka::editor::undo_history.
 */

#include "moka_editor_tests.h"

#include "moka_editor_position.h"
#include "moka_editor_text.h"
#include "moka_editor_undo_history.h"

#include <cstddef>
#include <string>
#include <string_view>


namespace moka::editor::test::p
{

/**
 * @brief Записывает место строкой «строка:байт» — для сравнения в проверках.
 * @param at Место.
 * @return Например, «1:3».
 */
std::string place(moka::editor::position at)
{
    return std::to_string(at.line) + ":" + std::to_string(at.byte);
}

/**
 * @brief Записывает правку в историю, как её делает редактор: курсор после правки — за вставкой.
 * @param history История.
 * @param operation Операция правки.
 * @param at Где правка.
 * @param removed Что было.
 * @param inserted Что стало.
 */
void record(moka::editor::undo_history &history, moka::editor::undo_history::operation operation,
            moka::editor::position at, std::string_view removed, std::string_view inserted)
{
    history.record(operation, at, removed, inserted, at, at,
                   moka::editor::text::advance(at, inserted));
}

}


/**
 * @brief Проверяет текст редактора.
 * @param context Счёт проверок.
 */
void moka::editor::test::text_tests(moka::test::context &context)
{
    context.set_case("text lines");
    {
        moka::editor::text text;
        MOKA_CHECK_EQUAL(context, static_cast<long long>(text.line_count()), 1);
        MOKA_CHECK_EQUAL(context, std::string{text.line(0)}, std::string{});
        text.set("a\nbc\n");
        MOKA_CHECK_EQUAL(context, static_cast<long long>(text.line_count()), 3);
        MOKA_CHECK_EQUAL(context, std::string{text.line(0)}, std::string{"a"});
        MOKA_CHECK_EQUAL(context, std::string{text.line(1)}, std::string{"bc"});
        MOKA_CHECK_EQUAL(context, std::string{text.line(2)}, std::string{});
        MOKA_CHECK_EQUAL(context, static_cast<long long>(text.size()), 5);
        MOKA_CHECK_EQUAL(context, moka::editor::test::p::place(text.end()), std::string{"2:0"});
        text.clear();
        MOKA_CHECK_EQUAL(context, static_cast<long long>(text.line_count()), 1);
        MOKA_CHECK_EQUAL(context, static_cast<long long>(text.size()), 0);
    }

    context.set_case("text cleaned on set");
    {
        moka::editor::text text;
        text.set("x\ty\r\n\tz\x01\xff");
        MOKA_CHECK_EQUAL(context, std::string{text.line(0)}, std::string{"x   y"});
        MOKA_CHECK_EQUAL(context, std::string{text.line(1)}, std::string{"    z��"});
        text.set("ok\xD0");
        MOKA_CHECK_EQUAL(context, std::string{text.data()}, std::string{"ok�"});
    }

    context.set_case("text insert and erase");
    {
        moka::editor::text text;
        text.set("abc\ndef");
        const moka::editor::position end = text.insert(moka::editor::position{0, 1}, "X\nY");
        MOKA_CHECK_EQUAL(context, std::string{text.data()}, std::string{"aX\nYbc\ndef"});
        MOKA_CHECK_EQUAL(context, moka::editor::test::p::place(end), std::string{"1:1"});
        MOKA_CHECK_EQUAL(context, static_cast<long long>(text.line_count()), 3);
        MOKA_CHECK_EQUAL(context, std::string{text.slice(moka::editor::position{0, 1}, end)},
                         std::string{"X\nY"});
        text.erase(moka::editor::position{0, 1}, end);
        MOKA_CHECK_EQUAL(context, std::string{text.data()}, std::string{"abc\ndef"});
        MOKA_CHECK_EQUAL(context, static_cast<long long>(text.line_count()), 2);
        text.erase(moka::editor::position{0, 3}, moka::editor::position{1, 0});
        MOKA_CHECK_EQUAL(context, std::string{text.data()}, std::string{"abcdef"});
        MOKA_CHECK_EQUAL(context, static_cast<long long>(text.line_count()), 1);
        text.insert(text.end(), "\n");
        MOKA_CHECK_EQUAL(context, static_cast<long long>(text.line_count()), 2);
        MOKA_CHECK_EQUAL(context, moka::editor::test::p::place(text.end()), std::string{"1:0"});
    }

    context.set_case("text places");
    {
        moka::editor::text text;
        text.set("aж\nb");
        MOKA_CHECK_EQUAL(context, static_cast<long long>(text.offset(moka::editor::position{1, 1})),
                         5);
        MOKA_CHECK_EQUAL(context, moka::editor::test::p::place(text.position_at(3)),
                         std::string{"0:3"});
        MOKA_CHECK_EQUAL(context, moka::editor::test::p::place(text.position_at(4)),
                         std::string{"1:0"});
        MOKA_CHECK_EQUAL(context,
                         moka::editor::test::p::place(text.next(moka::editor::position{0, 1})),
                         std::string{"0:3"});
        MOKA_CHECK_EQUAL(context,
                         moka::editor::test::p::place(text.next(moka::editor::position{0, 3})),
                         std::string{"1:0"});
        MOKA_CHECK_EQUAL(context,
                         moka::editor::test::p::place(text.previous(moka::editor::position{1, 0})),
                         std::string{"0:3"});
        MOKA_CHECK_EQUAL(context,
                         moka::editor::test::p::place(text.previous(moka::editor::position{0, 3})),
                         std::string{"0:1"});
        MOKA_CHECK_EQUAL(context, moka::editor::test::p::place(text.next(text.end())),
                         std::string{"1:1"});
        MOKA_CHECK_EQUAL(context,
                         moka::editor::test::p::place(text.previous(moka::editor::position{})),
                         std::string{"0:0"});
        MOKA_CHECK_EQUAL(context,
                         moka::editor::test::p::place(text.clamp(moka::editor::position{0, 2})),
                         std::string{"0:1"});
        MOKA_CHECK_EQUAL(context,
                         moka::editor::test::p::place(text.clamp(moka::editor::position{7, 9})),
                         std::string{"1:1"});
    }

    context.set_case("text words");
    {
        moka::editor::text text;
        text.set("dup swap\n  over");
        MOKA_CHECK_EQUAL(
            context, moka::editor::test::p::place(text.word_right(moka::editor::position{0, 3})),
            std::string{"0:8"});
        MOKA_CHECK_EQUAL(
            context, moka::editor::test::p::place(text.word_right(moka::editor::position{0, 8})),
            std::string{"1:6"});
        MOKA_CHECK_EQUAL(context,
                         moka::editor::test::p::place(text.word_left(moka::editor::position{1, 2})),
                         std::string{"0:4"});
        MOKA_CHECK_EQUAL(context,
                         moka::editor::test::p::place(text.word_left(moka::editor::position{0, 2})),
                         std::string{"0:0"});
    }

    context.set_case("text columns");
    {
        moka::editor::text text;
        text.set("жук ест\n   x");
        MOKA_CHECK_EQUAL(context, text.column(moka::editor::position{0, 7}), 4);
        MOKA_CHECK_EQUAL(context, moka::editor::test::p::place(text.at_column(0, 2)),
                         std::string{"0:4"});
        MOKA_CHECK_EQUAL(context, moka::editor::test::p::place(text.at_column(1, 9)),
                         std::string{"1:4"});
        MOKA_CHECK_EQUAL(context, static_cast<long long>(text.indent(1)), 3);
        MOKA_CHECK_EQUAL(context, static_cast<long long>(text.indent(0)), 0);
        MOKA_CHECK_EQUAL(context,
                         moka::editor::test::p::place(
                             moka::editor::text::advance(moka::editor::position{2, 3}, "ab")),
                         std::string{"2:5"});
        MOKA_CHECK_EQUAL(context,
                         moka::editor::test::p::place(
                             moka::editor::text::advance(moka::editor::position{2, 3}, "a\n\nbc")),
                         std::string{"4:2"});
    }
}

/**
 * @brief Проверяет историю правок.
 * @param context Счёт проверок.
 */
void moka::editor::test::undo_history_tests(moka::test::context &context)
{
    context.set_case("undo typing merges");
    {
        moka::editor::undo_history history{4096};
        moka::editor::test::p::record(history, moka::editor::undo_history::operation::typing,
                                      moka::editor::position{0, 0}, "", "a");
        moka::editor::test::p::record(history, moka::editor::undo_history::operation::typing,
                                      moka::editor::position{0, 1}, "", "b");
        // Не вплотную к набранному — новый шаг.
        moka::editor::test::p::record(history, moka::editor::undo_history::operation::typing,
                                      moka::editor::position{0, 5}, "", "c");
        const moka::editor::undo_history::step *step = history.undo();
        MOKA_CHECK(context, step && step->inserted == "c");
        step = history.undo();
        MOKA_CHECK(context, step && step->inserted == "ab" && step->removed.empty());
        MOKA_CHECK(context, history.undo() == nullptr);
        step = history.redo();
        MOKA_CHECK(context, step && step->inserted == "ab");
    }

    context.set_case("undo erasing merges");
    {
        moka::editor::undo_history history{4096};
        moka::editor::test::p::record(history, moka::editor::undo_history::operation::backspace,
                                      moka::editor::position{0, 4}, "d", "");
        moka::editor::test::p::record(history, moka::editor::undo_history::operation::backspace,
                                      moka::editor::position{0, 3}, "c", "");
        moka::editor::test::p::record(history, moka::editor::undo_history::operation::deletion,
                                      moka::editor::position{0, 3}, "e", "");
        moka::editor::test::p::record(history, moka::editor::undo_history::operation::deletion,
                                      moka::editor::position{0, 3}, "f", "");
        const moka::editor::undo_history::step *step = history.undo();
        MOKA_CHECK(context, step && step->removed == "ef");
        step = history.undo();
        MOKA_CHECK(context, step && step->removed == "cd");
        MOKA_CHECK(context, step && step->at == (moka::editor::position{0, 3}));
    }

    context.set_case("undo closed step");
    {
        moka::editor::undo_history history{4096};
        moka::editor::test::p::record(history, moka::editor::undo_history::operation::typing,
                                      moka::editor::position{0, 0}, "", "a");
        history.close();
        moka::editor::test::p::record(history, moka::editor::undo_history::operation::typing,
                                      moka::editor::position{0, 1}, "", "b");
        const moka::editor::undo_history::step *step = history.undo();
        MOKA_CHECK(context, step && step->inserted == "b");
        // Правка после отмены отбрасывает отменённый шаг.
        moka::editor::test::p::record(history, moka::editor::undo_history::operation::other,
                                      moka::editor::position{0, 1}, "", "x");
        MOKA_CHECK(context, history.redo() == nullptr);
        step = history.undo();
        MOKA_CHECK(context, step && step->inserted == "x");
    }

    context.set_case("undo saved state");
    {
        moka::editor::undo_history history{4096};
        MOKA_CHECK(context, history.is_saved());
        moka::editor::test::p::record(history, moka::editor::undo_history::operation::typing,
                                      moka::editor::position{0, 0}, "", "a");
        MOKA_CHECK(context, !history.is_saved());
        history.mark_saved();
        MOKA_CHECK(context, history.is_saved());
        // После сохранения набор не сливается с сохранённым шагом.
        moka::editor::test::p::record(history, moka::editor::undo_history::operation::typing,
                                      moka::editor::position{0, 1}, "", "b");
        MOKA_CHECK(context, !history.is_saved());
        history.undo();
        MOKA_CHECK(context, history.is_saved());
        history.undo();
        MOKA_CHECK(context, !history.is_saved());
        history.redo();
        MOKA_CHECK(context, history.is_saved());
        // Новая правка отбрасывает шаг «b», но не сохранённое состояние.
        moka::editor::test::p::record(history, moka::editor::undo_history::operation::other,
                                      moka::editor::position{0, 1}, "", "c");
        history.undo();
        MOKA_CHECK(context, history.is_saved());
        // А состояние, отброшенное вместе с шагами, больше не вернуть.
        history.redo();
        history.mark_saved();
        history.undo();
        moka::editor::test::p::record(history, moka::editor::undo_history::operation::other,
                                      moka::editor::position{0, 1}, "", "d");
        MOKA_CHECK(context, !history.is_saved());
        history.undo();
        MOKA_CHECK(context, !history.is_saved());
        history.undo();
        MOKA_CHECK(context, !history.is_saved());
    }

    context.set_case("undo capacity");
    {
        const std::size_t step_size = sizeof(moka::editor::undo_history::step);
        moka::editor::undo_history history{3 * step_size + 3};
        for (std::size_t i = 0; i < 5; ++i)
        {
            moka::editor::test::p::record(history, moka::editor::undo_history::operation::other,
                                          moka::editor::position{0, i}, "", "x");
        }
        int count = 0;
        while (history.undo())
            ++count;
        MOKA_CHECK_EQUAL(context, count, 3);
        MOKA_CHECK(context, !history.is_saved());

        // Один шаг больше предела остаётся.
        history.clear();
        MOKA_CHECK(context, history.is_saved());
        moka::editor::test::p::record(history, moka::editor::undo_history::operation::other,
                                      moka::editor::position{0, 0}, std::string(1000, 'y'), "");
        const moka::editor::undo_history::step *step = history.undo();
        MOKA_CHECK(context, step && step->removed.size() == 1000);
    }
}
