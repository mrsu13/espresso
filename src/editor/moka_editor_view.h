#pragma once

#include "moka_editor_highlighter.h"
#include "moka_editor_position.h"
#include "moka_editor_text.h"
#include "moka_editor_theme.h"
#include "moka_non_copyable.h"
#include "moka_vt_writer.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>


namespace moka::editor
{

class view : moka::non_copyable
{

public:

    explicit view(moka::vt::writer &output);

    void start(int columns, int rows);
    void stop();
    void invalidate();
    void set_theme(const moka::editor::theme &theme);
    void set_highlighter(const moka::editor::highlighter *highlighter);
    void set_title(std::string_view left, std::string_view right);
    void set_status(std::string_view text, int max_rows);
    int text_rows() const;
    inline std::size_t top() const;
    void scroll(std::ptrdiff_t lines);
    void scroll_to(const moka::editor::text &text, moka::editor::position cursor);
    moka::editor::position position_at(const moka::editor::text &text,
                                       moka::editor::position cursor, int row, int column) const;
    void bell();
    void draw(const moka::editor::text &text, moka::editor::position cursor,
              moka::editor::position anchor);

private:

    std::string_view style(moka::editor::highlighter::role role) const;
    void scroll_screen(int text_rows);
    void update_row(int row);
    void make_text_row(const moka::editor::text &text, std::size_t line,
                       moka::editor::position from, moka::editor::position to, int shift);
    void make_bar_row(std::string_view left, std::string_view right);
    int shift(int column, int width) const;
    void write_csi(int first, int second, char final_byte);
    void flush();

    /** @brief Куда выводить: терминал или, в проверках, разборщик с экраном. */
    moka::vt::writer &_output;

    /** @brief Вид ролей подсветки; все пустые — текст без подсветки. */
    moka::editor::theme _theme;

    /** @brief Роли байтов текста; @c nullptr — подсветки нет. */
    const moka::editor::highlighter *_highlighter;

    /** @brief Ширина экрана, знакоместа. */
    int _columns;

    /** @brief Высота экрана, строки: заголовок, текст и строки сообщения. */
    int _rows;

    /** @brief Первая строка текста, видная на экране; её двигают курсор и scroll(). */
    std::size_t _top;

    /**
     * @brief Первая строка текста, видная на экране после прошлого draw(): от неё
     *        считается прокрутка.
     */
    std::size_t _drawn_top;

    /** @brief Сколько строк экрана занимал текст при прошлом draw(); 0 — экран рисуется заново. */
    int _drawn_text_rows;

    /**
     * @brief Что выведено в каждую строку экрана: байты после перехода в её начало.
     *
     * draw() выводит строку, только если её новые байты другие, поэтому
     * знак, набранный в одной строке, меняет на экране одну эту строку и
     * заголовок. Байты строки начинаются и кончаются видом текста по
     * умолчанию; пустая строка — стирание до конца строки.
     */
    std::vector<std::string> _shown;

    /** @brief Заголовок: начало — слева, конец — справа. */
    std::string _title_left;

    /** @brief Конец заголовка: признак изменений и место курсора. */
    std::string _title_right;

    /**
     * @brief Строки сообщения внизу, уже разбитые по ширине экрана.
     *
     * Строк всегда @c moka::editor::MAX_STATUS_ROWS: их память служит
     * каждому сообщению, а занято из них @c _status_rows.
     */
    std::vector<std::string> _status;

    /** @brief Сколько строк экрана занимает сообщение, от 1 до @c moka::editor::MAX_STATUS_ROWS. */
    int _status_rows;

    /**
     * @brief Байты строки экрана, которую собирает draw().
     *
     * Строка собирается здесь, а не в новой строке на каждую клавишу:
     * память буферов остаётся прежней, и на клавишу её не берут.
     */
    std::string _row;

    /** @brief Вывод одного draw(): уходит к получателю одним куском. */
    std::string _out;
};

}


// Реализация

// Открытые

/**
 * @brief Возвращает первую строку текста, видную на экране.
 * @return Номер строки.
 */
std::size_t moka::editor::view::top() const
{
    return _top;
}
