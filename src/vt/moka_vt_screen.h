#pragma once

#include "moka_non_copyable.h"
#include "moka_vt_cell.h"
#include "moka_vt_command.h"
#include "moka_vt_config.h"
#include "moka_vt_interpreter.h"
#include "moka_vt_scrollback.h"
#include "moka_vt_style.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>


namespace moka::vt
{

class screen : public moka::vt::interpreter, moka::non_copyable
{

public:

    /** @brief Какие события мыши программа просит сообщать: @c CSI ?1000h, @c ?1002h, @c ?1003h. */
    enum class mouse_tracking_mode
    {
        /** @brief Никакие. */
        off,

        /** @brief Нажатия и отпускания кнопок и колесо (@c ?1000h). */
        buttons,

        /** @brief И движение с нажатой кнопкой (@c ?1002h). */
        drag,

        /** @brief И любое движение (@c ?1003h). */
        motion,
    };

    /** @brief Столбцы строки: с @c first по @c last включительно. */
    struct span
    {
        /** @brief Первый столбец, с 0. */
        int first = 0;

        /** @brief Последний столбец. */
        int last = 0;
    };

    screen(int columns, int rows);

    void reset();

    inline int columns() const;
    inline int rows() const;
    inline const moka::vt::cell &cell(int row, int column) const;
    inline int cursor_row() const;
    inline int cursor_column() const;
    inline bool is_wrap_pending() const;
    inline bool is_cursor_visible() const;
    inline bool is_alternate() const;
    inline moka::vt::screen::mouse_tracking_mode mouse_tracking() const;
    inline bool is_sgr_mouse() const;

    inline const moka::vt::scrollback &scrollback() const;
    inline int view_offset() const;
    void scroll_view(int count);
    void reset_view();
    moka::vt::cell view_cell(int row, int column) const;

    inline std::uint64_t changed_rows() const;
    inline moka::vt::screen::span changed_columns(int row) const;
    inline const moka::vt::style &current_style() const;
    inline int pending_scroll() const;
    void clear_changes();
    bool take_bell();

    void print(std::uint32_t code_point) override;
    void execute(std::uint8_t control) override;
    void csi(const moka::vt::command &command) override;
    void esc(const moka::vt::command &command) override;

private:

    /**
     * @brief Запомненное положение курсора (@c ESC @c 7, @c CSI @c s, вход на альтернативный экран).
     */
    struct saved_cursor
    {
        /** @brief Строка курсора, с 0. */
        int row = 0;

        /** @brief Столбец курсора, с 0. */
        int column = 0;

        /** @brief Вид текста, действовавший при запоминании. */
        moka::vt::style style{};

        /** @brief Ждал ли курсор переноса в последнем столбце. */
        bool is_wrap_pending = false;
    };

    /**
     * @brief Сетка знакомест с её курсором — основная или альтернативная.
     *
     * У каждой сетки свои курсор, вид текста, область прокрутки и
     * запомненный курсор, поэтому полноэкранная программа на альтернативном
     * экране не сбивает их у оболочки на основном.
     */
    struct buffer
    {
        /** @brief Знакоместа по строкам: строка @c r, столбец @c c — элемент @c r × столбцов + @c c. */
        std::vector<moka::vt::cell> cells{};

        /** @brief Строка курсора, с 0. */
        int cursor_row = 0;

        /** @brief Столбец курсора, с 0. */
        int cursor_column = 0;

        /** @brief Текущий вид текста: с ним выводятся знаки, его фоном стирается экран. */
        moka::vt::style style{};

        /**
         * @brief Знак выведен в последний столбец, и курсор ждёт переноса.
         *
         * Перенос откладывается до следующего знака, как в VT220: CR после
         * знака в последнем столбце возвращает курсор в начало той же
         * строки, а не следующей.
         */
        bool is_wrap_pending = false;

        /** @brief Верхняя строка области прокрутки, с 0. */
        int scroll_top = 0;

        /** @brief Нижняя строка области прокрутки, с 0, включительно. */
        int scroll_bottom = 0;

        /** @brief Запомненный курсор; действителен, если @c has_saved. */
        moka::vt::screen::saved_cursor saved{};

        /** @brief Запоминался ли курсор: без этого его восстановление ничего не делает. */
        bool has_saved = false;
    };

    inline moka::vt::screen::buffer &active();
    inline const moka::vt::screen::buffer &active() const;
    inline std::size_t index(int row, int column) const;
    inline moka::vt::cell *cell_at(int row, int column);

    moka::vt::cell blank() const;
    void reset_buffer(moka::vt::screen::buffer &buffer);
    void move_cursor(int row, int column);
    void line_feed();
    void reverse_index();
    void scroll_up(int top, int bottom, int count);
    void scroll_down(int top, int bottom, int count);
    void erase(int row, int first, int last);
    void erase_display(int mode);
    void erase_line(int mode);
    void insert_characters(int count);
    void delete_characters(int count);
    void insert_lines(int count);
    void delete_lines(int count);
    void set_scroll_region(const moka::vt::command &command);
    void save_cursor();
    void restore_cursor();
    void set_mode(int mode, bool is_set);
    void set_alternate(bool is_alternate);
    void set_style(const moka::vt::command &command);
    int extended_color(const moka::vt::command &command, int &index) const;
    void mark_rows(int first, int last);
    void mark_cells(int row, int first, int last);
    void mark_all();

    /** @brief Число столбцов. */
    int _columns;

    /** @brief Число строк, не больше @c moka::vt::MAX_ROWS. */
    int _rows;

    /** @brief Сетки: [0] — основная, [1] — альтернативная; обе выделяются в конструкторе. */
    std::array<moka::vt::screen::buffer, 2> _buffers;

    /**
     * @brief История экрана: строки, ушедшие за верхний край основного экрана.
     *
     * Строка попадает сюда, когда перевод строки прокручивает основной экран
     * целиком; память выделяется в конструкторе.
     */
    moka::vt::scrollback _scrollback;

    /**
     * @brief На сколько строк показ сдвинут вверх, в историю; 0 — показаны текущие строки.
     *
     * Сдвигает scroll_view(), а любой вывод возвращает в 0. На
     * альтернативном экране всегда 0.
     */
    int _view_offset;

    /** @brief Показан ли альтернативный экран (@c CSI ?1049h). */
    bool _is_alternate;

    /** @brief Виден ли курсор (@c CSI ?25h и @c CSI ?25l); общий для обеих сеток. */
    bool _is_cursor_visible;

    /** @brief Включён ли перенос в конце строки (@c CSI ?7h и @c CSI ?7l); общий для обеих сеток. */
    bool _is_autowrap_on;

    /** @brief Какие события мыши программа просит сообщать; общее для обеих сеток. */
    moka::vt::screen::mouse_tracking_mode _mouse_tracking;

    /** @brief Просит ли программа отчёты мыши в кодировке SGR (@c CSI ?1006h). */
    bool _is_sgr_mouse;

    /**
     * @brief Изменённые строки показанной сетки: разряд @c r — строка @c r.
     *
     * Рисование перерисовывает отмеченные строки и вызывает clear_changes().
     */
    std::uint64_t _changed_rows;

    /**
     * @brief Изменённые столбцы строк, отмеченных в @c _changed_rows.
     *
     * Рисование перерисовывает только их: выведенная строка меняет в
     * строке экрана несколько знакомест, а перерисовка всей строки
     * стоила десятков знаков. Для строки без отметки не значит ничего.
     */
    std::array<moka::vt::screen::span, moka::vt::MAX_ROWS> _changed_columns;

    /**
     * @brief На сколько строк весь экран прокрутился вверх после clear_changes().
     *
     * Рисование сдвигает изображение на столько же строк — это быстрее, чем
     * рисовать строки заново, — а затем перерисовывает отмеченные в
     * @c _changed_rows. Отметки при прокрутке сдвигаются вместе со строками.
     * Прокрутка части экрана сдвигом не учитывается: её строки просто
     * отмечаются изменёнными.
     */
    int _pending_scroll;

    /** @brief Пришёл ли BEL после последнего take_bell(). */
    bool _is_bell_pending;
};

}


// Реализация

// Открытые

/**
 * @brief Возвращает число столбцов.
 * @return Ширина экрана в знакоместах.
 */
int moka::vt::screen::columns() const
{
    return _columns;
}

/**
 * @brief Возвращает число строк.
 * @return Высота экрана в знакоместах.
 */
int moka::vt::screen::rows() const
{
    return _rows;
}

/**
 * @brief Возвращает знакоместо показанной сетки.
 * @param row Строка, с 0, меньше rows().
 * @param column Столбец, с 0, меньше columns().
 * @return Знакоместо; ссылка действительна до следующего изменения экрана.
 */
const moka::vt::cell &moka::vt::screen::cell(int row, int column) const
{
    return active().cells[index(row, column)];
}

/**
 * @brief Возвращает строку курсора показанной сетки.
 * @return Строка, с 0.
 */
int moka::vt::screen::cursor_row() const
{
    return active().cursor_row;
}

/**
 * @brief Возвращает столбец курсора показанной сетки.
 *
 * Когда курсор ждёт переноса, это последний столбец.
 *
 * @return Столбец, с 0.
 */
int moka::vt::screen::cursor_column() const
{
    return active().cursor_column;
}

/**
 * @brief Сообщает, ждёт ли курсор показанной сетки переноса.
 *
 * Так бывает после знака в последнем столбце: следующий знак встанет в
 * начало следующей строки, а не в этот столбец.
 *
 * @return @c true, если перенос отложен до следующего знака.
 */
bool moka::vt::screen::is_wrap_pending() const
{
    return active().is_wrap_pending;
}

/**
 * @brief Сообщает, виден ли курсор.
 * @return @c false после @c CSI ?25l, @c true после @c CSI ?25h и сначала.
 */
bool moka::vt::screen::is_cursor_visible() const
{
    return _is_cursor_visible;
}

/**
 * @brief Сообщает, какие события мыши программа просит сообщать.
 *
 * Сам экран о мыши не знает: отчёты по мыши PS/2 шлёт в ввод терминал
 * (moka::vt::terminal), если программа их просит.
 *
 * @return Последний из @c CSI ?1000h, @c ?1002h, @c ?1003h; после любого
 *         из них с @c l и сначала — @c off.
 */
moka::vt::screen::mouse_tracking_mode moka::vt::screen::mouse_tracking() const
{
    return _mouse_tracking;
}

/**
 * @brief Сообщает, просит ли программа отчёты мыши в кодировке SGR.
 * @return @c true между @c CSI ?1006h и @c CSI ?1006l.
 */
bool moka::vt::screen::is_sgr_mouse() const
{
    return _is_sgr_mouse;
}

/**
 * @brief Сообщает, показан ли альтернативный экран.
 * @return @c true между @c CSI ?1049h и @c CSI ?1049l.
 */
bool moka::vt::screen::is_alternate() const
{
    return _is_alternate;
}

/**
 * @brief Возвращает историю экрана.
 * @return История: строки, ушедшие за верхний край основного экрана.
 */
const moka::vt::scrollback &moka::vt::screen::scrollback() const
{
    return _scrollback;
}

/**
 * @brief Возвращает, на сколько строк показ сдвинут в историю.
 * @return 0 — показаны текущие строки; больше — столько строк истории над ними.
 */
int moka::vt::screen::view_offset() const
{
    return _view_offset;
}

/**
 * @brief Возвращает отметки изменённых строк.
 * @return Разряд @c r установлен, если строку @c r нужно перерисовать.
 */
std::uint64_t moka::vt::screen::changed_rows() const
{
    return _changed_rows;
}

/**
 * @brief Возвращает текущий вид текста: с ним выводятся новые знаки.
 * @return Вид текста показанной сетки, как его задали последовательности @c SGR.
 */
const moka::vt::style &moka::vt::screen::current_style() const
{
    return active().style;
}

/**
 * @brief Возвращает изменённые столбцы строки.
 * @param row Строка с 0, отмеченная в changed_rows().
 * @return Столбцы, которые нужно перерисовать.
 */
moka::vt::screen::span moka::vt::screen::changed_columns(int row) const
{
    return _changed_columns[static_cast<std::size_t>(row)];
}

/**
 * @brief Возвращает, на сколько строк весь экран прокрутился вверх с последнего clear_changes().
 * @return Число строк, от 0 до rows().
 */
int moka::vt::screen::pending_scroll() const
{
    return _pending_scroll;
}


// Закрытые

/**
 * @brief Возвращает показанную сетку.
 * @return Основная или альтернативная сетка.
 */
moka::vt::screen::buffer &moka::vt::screen::active()
{
    return _buffers[_is_alternate ? 1 : 0];
}

/**
 * @brief Возвращает показанную сетку.
 * @return Основная или альтернативная сетка.
 */
const moka::vt::screen::buffer &moka::vt::screen::active() const
{
    return _buffers[_is_alternate ? 1 : 0];
}

/**
 * @brief Переводит строку и столбец в номер элемента сетки.
 * @param row Строка, с 0.
 * @param column Столбец, с 0.
 * @return Номер элемента в @c buffer::cells.
 */
std::size_t moka::vt::screen::index(int row, int column) const
{
    return static_cast<std::size_t>(row * _columns + column);
}

/**
 * @brief Возвращает указатель на знакоместо показанной сетки.
 *
 * Знакоместа строк идут подряд, поэтому указатель годится и как начало
 * отрезка для @c std::copy и @c std::fill; строка @c rows() со столбцом 0
 * даёт указатель за конец сетки.
 *
 * @param row Строка, с 0, не больше rows().
 * @param column Столбец, с 0.
 * @return Указатель на знакоместо.
 */
moka::vt::cell *moka::vt::screen::cell_at(int row, int column)
{
    return active().cells.data() + index(row, column);
}
