/**
 * @file moka_editor_view.h
 * @brief Объявление экрана полноэкранного редактора moka::editor::view.
 */

/**
 * @file moka_editor_view.cpp
 * @brief Экран полноэкранного редактора: заголовок, текст и сообщение — через поток вывода.
 */

#include "moka_editor_view.h"

#include "moka_editor_config.h"
#include "moka_vt_utf8.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <charconv>
#include <cstdint>


/**
 * @class moka::editor::view
 * @brief Экран полноэкранного редактора (раздел 8.1 документа об устройстве).
 *
 * Первая строка экрана — заголовок в инверсии, последние — сообщение или
 * подсказка, тоже в инверсии; между ними — текст. Длинное сообщение
 * занимает до @c moka::editor::MAX_STATUS_ROWS строк, и текст на это
 * время теряет строки снизу. Экран — альтернативный (start(), stop()),
 * рисуется последовательностями ANSI в потоке вывода, поэтому так же
 * выглядит и в терминале ПК.
 *
 * draw() выводит только изменившиеся строки: вид каждой строки экрана
 * запоминается байтами, которые её вывели. Когда текст прокручивается
 * меньше чем на высоту окна, строки сдвигает сам терминал — областью
 * прокрутки и @c SU / @c SD, — и выводятся только новые строки; на
 * последовательной линии это заметно быстрее. Строки собираются в
 * буферах, которые служат каждой клавише, так что на клавишу память не
 * берётся, пока строки не станут длиннее прежних.
 *
 * Подсветку синтаксиса даёт moka::editor::highlighter — роль каждого
 * байта, — а вид ролей тема (moka::editor::theme): последовательность
 * @c SGR на роль; выделение — инверсия поверх неё.
 *
 * Строки окна за концом текста залиты знаком ░ во всю ширину — так в kilo
 * их отмечает тильда, — чтобы было видно, где текст кончается.
 *
 * Строка шире экрана не переносится. Строка с курсором сдвигается вбок
 * на полэкрана, когда курсор уходит за край, как в nano; в первом её
 * столбце тогда знак «, а у строки, которая не уместилась справа, в
 * последнем столбце знак ». Остальные строки показаны с начала.
 * Выделение — инверсией, и выделенный перевод строки — тоже: одним
 * знакоместом за концом строки. Курсор стоит там, где его рисует
 * терминал; на время вывода он скрыт, чтобы не мелькал.
 */


namespace moka::editor::p
{

/** @brief Байты пустой строки экрана: стереть её до конца. */
constexpr std::string_view BLANK_ROW = "\x1b[K";

/** @brief Знак в первом столбце строки, сдвинутой вбок: левее есть ещё текст. */
constexpr std::string_view MORE_LEFT = "«";

/** @brief Знак в последнем столбце строки, которая не уместилась: правее есть ещё текст. */
constexpr std::string_view MORE_RIGHT = "»";

/** @brief Знак, которым залиты строки окна за концом текста. */
constexpr std::string_view FILLER = "░";

/** @brief Включить инверсию (@c SGR 7). */
constexpr std::string_view INVERSE_ON = "\x1b[7m";

/** @brief Выключить инверсию (@c SGR 27). */
constexpr std::string_view INVERSE_OFF = "\x1b[27m";

/** @brief Вид текста по умолчанию (@c SGR 0): после вида роли подсветки. */
constexpr std::string_view RESET = "\x1b[0m";

/**
 * @brief Добавляет к строке экрана знаки текста, пока они помещаются до столбца.
 *
 * Управляющие знаки становятся пробелами: в сообщения они могут попасть
 * из вывода Форта.
 *
 * @param row Байты строки экрана.
 * @param text Текст UTF-8.
 * @param limit Столбец, до которого можно дойти, не включая его.
 * @param column Столбец, с которого текст начинается; после — столбец за последним знаком.
 */
void append_chars(std::string &row, std::string_view text, int limit, int &column)
{
    std::size_t index = 0;
    while (index < text.size() && column < limit)
    {
        const std::size_t next = moka::vt::utf8::next(text, index);
        if (static_cast<std::uint8_t>(text[index]) < 0x20)
            row.push_back(' ');
        else
            row.append(text.substr(index, next - index));
        index = next;
        ++column;
    }
}

/**
 * @brief Находит, где кончаются первые знаки текста.
 * @param text Текст UTF-8.
 * @param count Сколько знаков.
 * @return Смещение за ними, байты; если знаков меньше — длина текста.
 */
std::size_t chars_end(std::string_view text, int count)
{
    std::size_t index = 0;
    for (int i = 0; i < count && index < text.size(); ++i)
        index = moka::vt::utf8::next(text, index);
    return index;
}

/**
 * @brief Сообщает, пробел ли байт сообщения: по пробелам сообщение переносится.
 * @param byte Байт.
 * @return @c true для пробела и управляющих знаков — они показываются пробелами.
 */
constexpr bool is_status_space(char byte)
{
    return static_cast<std::uint8_t>(byte) <= 0x20;
}

}


// Открытые

/**
 * @brief Создаёт экран; выводить он начинает после start().
 * @param output Куда выводить; должен жить дольше экрана.
 */
moka::editor::view::view(moka::vt::writer &output)
    : _output{output}
    , _theme{}
    , _highlighter{nullptr}
    , _columns{0}
    , _rows{0}
    , _top{0}
    , _drawn_top{0}
    , _drawn_text_rows{0}
    , _shown{}
    , _title_left{}
    , _title_right{}
    , _status{}
    , _status_rows{1}
    , _row{}
    , _out{}
{
}

/**
 * @brief Переходит на альтернативный экран и очищает его.
 *
 * Перенос в конце строки на это время выключен (@c ESC @c [?7l): знак в
 * последнем столбце последней строки не прокручивает экран ни на плате,
 * ни в терминале ПК. Включены отчёты мыши — нажатия, отпускания и
 * протяжка (@c ?1002h) в кодировке SGR (@c ?1006h): их шлют и терминал
 * ПК, и терминал платы по мыши PS/2. Сам экран рисует draw().
 *
 * @param columns Ширина экрана, знакоместа; не меньше 8.
 * @param rows Высота экрана, строки; не меньше 4.
 */
void moka::editor::view::start(int columns, int rows)
{
    assert(columns >= 8 && rows >= 4);
    _columns = columns;
    _rows = rows;
    _top = 0;
    _drawn_top = 0;
    _drawn_text_rows = 0;
    _shown.assign(static_cast<std::size_t>(rows), std::string{moka::editor::p::BLANK_ROW});
    _status.assign(static_cast<std::size_t>(moka::editor::MAX_STATUS_ROWS), std::string{});
    _status_rows = 1;
    _out.append("\x1b[?1049h\x1b[?7l\x1b[?1002h\x1b[?1006h\x1b[0m\x1b[H\x1b[2J");
    flush();
}

/**
 * @brief Возвращается с альтернативного экрана: экран оболочки — каким был.
 *
 * Перенос в конце строки и курсор снова включены, отчёты мыши — выключены.
 * Память строк экрана отдаётся.
 */
void moka::editor::view::stop()
{
    _out.append("\x1b[0m\x1b[?1006l\x1b[?1002l\x1b[?7h\x1b[?25h\x1b[?1049l");
    flush();
    _shown = std::vector<std::string>{};
    _status = std::vector<std::string>{};
    _title_left = std::string{};
    _title_right = std::string{};
    _row = std::string{};
    _out = std::string{};
}

/**
 * @brief Очищает экран: следующий draw() рисует его заново целиком (Ctrl+L).
 */
void moka::editor::view::invalidate()
{
    _out.append("\x1b[0m\x1b[2J");
    for (std::string &shown : _shown)
        shown.assign(moka::editor::p::BLANK_ROW);
    _drawn_text_rows = 0;
}

/**
 * @brief Задаёт вид ролей подсветки синтаксиса.
 * @param theme Тема; её строки должны жить дольше экрана.
 */
void moka::editor::view::set_theme(const moka::editor::theme &theme)
{
    _theme = theme;
}

/**
 * @brief Задаёт подсветку синтаксиса: по ней строки текста получают вид ролей.
 * @param highlighter Подсветка; должна жить дольше экрана; @c nullptr — подсветки нет.
 */
void moka::editor::view::set_highlighter(const moka::editor::highlighter *highlighter)
{
    _highlighter = highlighter;
}

/**
 * @brief Задаёт заголовок: начало слева, конец справа.
 *
 * Если обе части не помещаются, начало обрезается. Перед началом —
 * пробел, после конца — тоже.
 *
 * @param left Начало: имя слова.
 * @param right Конец: признак изменений и место курсора.
 */
void moka::editor::view::set_title(std::string_view left, std::string_view right)
{
    _title_left.assign(left);
    _title_right.assign(right);
}

/**
 * @brief Задаёт сообщение внизу экрана.
 *
 * Сообщение переносится по словам на ширину экрана; не уместившееся в
 * @p max_rows строк обрезается, и в конце последней строки ставится ».
 * Управляющие знаки, в том числе переводы строки, — пробелы.
 *
 * @param text Сообщение UTF-8; пустое — пустая строка.
 * @param max_rows Сколько строк экрана оно может занять, от 1 до
 *        @c moka::editor::MAX_STATUS_ROWS.
 */
void moka::editor::view::set_status(std::string_view text, int max_rows)
{
    const int limit = std::clamp(max_rows, 1, static_cast<int>(_status.size()));
    // Перед сообщением — пробел, как перед заголовком.
    const int width = _columns - 1;
    std::string_view rest = text;
    _status_rows = 0;
    while (true)
    {
        while (!rest.empty() && moka::editor::p::is_status_space(rest.front()))
            rest.remove_prefix(1);
        std::string &row = _status[static_cast<std::size_t>(_status_rows++)];
        if (moka::vt::utf8::length(rest) <= width)
        {
            row.assign(rest);
            break;
        }
        if (_status_rows == limit)
        {
            row.assign(rest.substr(0, moka::editor::p::chars_end(rest, width - 1)));
            row.append(moka::editor::p::MORE_RIGHT);
            break;
        }
        // Перенос — по последнему пробелу, который помещается в строку;
        // слово длиннее строки режется.
        const std::size_t cut = moka::editor::p::chars_end(rest, width);
        std::size_t end = cut;
        while (end > 0 && !moka::editor::p::is_status_space(rest[end]))
            --end;
        if (end == 0)
            end = cut;
        row.assign(rest.substr(0, end));
        rest.remove_prefix(end);
    }
}

/**
 * @brief Возвращает, сколько строк экрана занимает текст при нынешнем сообщении.
 * @return Высота окна текста, не меньше 1.
 */
int moka::editor::view::text_rows() const
{
    return std::max(1, _rows - 1 - _status_rows);
}

/**
 * @brief Сдвигает окно текста на заданное число строк (PgUp, PgDn).
 *
 * Выйти за начало окно не может; за конец текста его не пустит draw(),
 * а курсор останется видным.
 *
 * @param lines На сколько строк: больше нуля — вниз, к концу текста.
 */
void moka::editor::view::scroll(std::ptrdiff_t lines)
{
    if (lines < 0)
        _top -= std::min(_top, static_cast<std::size_t>(-lines));
    else
        _top += static_cast<std::size_t>(lines);
}

/**
 * @brief Находит место текста под знакоместом экрана — для мыши.
 *
 * Строка выше окна текста — его первая строка, ниже — последняя; за
 * концом строки текста — её конец. Строка с курсором сдвинута вбок, как
 * её рисует draw(): знак « в первом столбце — знак, который он закрывает.
 *
 * @param text Текст.
 * @param cursor Курсор: по нему видно, какая строка сдвинута.
 * @param row Строка экрана, с 0: строка 0 — заголовок.
 * @param column Столбец экрана, с 0.
 * @return Место в тексте.
 */
moka::editor::position moka::editor::view::position_at(const moka::editor::text &text,
                                                       moka::editor::position cursor, int row,
                                                       int column) const
{
    const int rows = text_rows();
    const std::size_t line = std::min(
        _top + static_cast<std::size_t>(std::clamp(row - 1, 0, rows - 1)), text.line_count() - 1);
    const int width = moka::vt::utf8::length(text.line(line));
    // Столбец k показывает знак номер «сдвиг + k»; « в столбце 0 закрывает знак «сдвиг».
    const int shift = line == cursor.line ? this->shift(text.column(cursor), width) : 0;
    return text.at_column(line, shift + std::max(column, 0));
}

/**
 * @brief Подаёт звонок: он уйдёт к получателю вместе со следующим draw().
 */
void moka::editor::view::bell()
{
    _out.push_back('\a');
}

/**
 * @brief Рисует экран: заголовок, текст с курсором и выделением, сообщение.
 *
 * Окно текста сдвигается так, чтобы курсор был виден, а за концом текста
 * не оставалось пустых строк, если выше есть текст. Выводятся только
 * изменившиеся строки (см. описание класса).
 *
 * @param text Текст.
 * @param cursor Курсор.
 * @param anchor Якорь выделения: выделен текст от него до курсора; равен курсору — выделения нет.
 */
void moka::editor::view::draw(const moka::editor::text &text, moka::editor::position cursor,
                              moka::editor::position anchor)
{
    const int rows = text_rows();
    scroll_to(text, cursor);
    _out.append("\x1b[?25l");
    scroll_screen(rows);

    make_bar_row(_title_left, _title_right);
    update_row(0);

    const moka::editor::position from = std::min(cursor, anchor);
    const moka::editor::position to = std::max(cursor, anchor);
    const int column = text.column(cursor);
    const int cursor_shift = shift(column, moka::vt::utf8::length(text.line(cursor.line)));
    for (int i = 0; i < rows; ++i)
    {
        const std::size_t line = _top + static_cast<std::size_t>(i);
        if (line < text.line_count())
            make_text_row(text, line, from, to, line == cursor.line ? cursor_shift : 0);
        else
        {
            _row.clear();
            for (int column = 0; column < _columns; ++column)
                _row.append(moka::editor::p::FILLER);
        }
        update_row(1 + i);
    }

    // Строк сообщения меньше, чем оно заняло бы, только на очень низком экране.
    for (int i = 0; i < _rows - 1 - rows; ++i)
    {
        make_bar_row(i < _status_rows ? std::string_view{_status[static_cast<std::size_t>(i)]}
                                      : std::string_view{},
                     {});
        update_row(1 + rows + i);
    }

    write_csi(static_cast<int>(cursor.line - _top) + 2, column - cursor_shift + 1, 'H');
    _out.append("\x1b[?25h");
    flush();
}


/**
 * @brief Сдвигает окно текста так, чтобы курсор был виден.
 *
 * За концом текста окно не оставляет пустых строк, если выше есть текст:
 * так после удаления строк в конце окно поднимается. draw() делает это
 * сам; до него — чтобы знать, какие строки будут видны (top(),
 * text_rows()), например для подсветки.
 *
 * @param text Текст.
 * @param cursor Курсор.
 */
void moka::editor::view::scroll_to(const moka::editor::text &text, moka::editor::position cursor)
{
    const std::size_t rows = static_cast<std::size_t>(text_rows());
    if (cursor.line < _top)
        _top = cursor.line;
    else if (cursor.line >= _top + rows)
        _top = cursor.line - rows + 1;
    const std::size_t count = text.line_count();
    _top = std::min(_top, count > rows ? count - rows : 0);
}


// Закрытые

/**
 * @brief Возвращает вид роли подсветки по теме.
 * @param role Роль.
 * @return Последовательность @c SGR; пустая — вид по умолчанию.
 */
std::string_view moka::editor::view::style(moka::editor::highlighter::role role) const
{
    switch (role)
    {
        case moka::editor::highlighter::role::plain:
            break;

        case moka::editor::highlighter::role::comment:
            return _theme.comment;

        case moka::editor::highlighter::role::string:
            return _theme.string;

        case moka::editor::highlighter::role::number:
            return _theme.number;

        case moka::editor::highlighter::role::keyword:
            return _theme.keyword;

        case moka::editor::highlighter::role::name:
            return _theme.name;

        case moka::editor::highlighter::role::local:
            return _theme.local;

        case moka::editor::highlighter::role::word:
            return _theme.word;

        case moka::editor::highlighter::role::unknown:
            return _theme.unknown;
    }
    return {};
}

/**
 * @brief Прокручивает текст на экране средствами терминала, если окно сдвинулось ненамного.
 *
 * Область прокрутки — строки текста; @c SU или @c SD сдвигают их, а
 * запомненный вид строк сдвигается вместе с ними: новые строки окна
 * пустые, их выведет draw(). Если высота окна изменилась или сдвиг не
 * меньше её, прокрутки нет: draw() выводит строки заново.
 *
 * @param text_rows Высота окна текста.
 */
void moka::editor::view::scroll_screen(int text_rows)
{
    const std::size_t drawn_top = _drawn_top;
    const bool is_same_window = _drawn_text_rows == text_rows;
    _drawn_top = _top;
    _drawn_text_rows = text_rows;
    if (!is_same_window || _top == drawn_top)
        return;

    const bool is_up = _top > drawn_top;
    const std::size_t distance = is_up ? _top - drawn_top : drawn_top - _top;
    if (distance >= static_cast<std::size_t>(text_rows))
        return;
    const int count = static_cast<int>(distance);

    // Новые строки области терминал стирает текущим фоном — фоном по умолчанию.
    _out.append("\x1b[0m");
    write_csi(2, text_rows + 1, 'r');
    write_csi(count, 0, is_up ? 'S' : 'T');
    _out.append("\x1b[r");

    const std::vector<std::string>::iterator first = _shown.begin() + 1;
    const std::vector<std::string>::iterator last = first + text_rows;
    const std::vector<std::string>::iterator blank_first = is_up ? last - count : first;
    std::rotate(first, is_up ? first + count : last - count, last);
    for (std::vector<std::string>::iterator row = blank_first; row != blank_first + count; ++row)
        row->assign(moka::editor::p::BLANK_ROW);
}

/**
 * @brief Выводит строку экрана, собранную в @c _row, если её байты другие, чем были.
 * @param row Строка экрана, с 0.
 */
void moka::editor::view::update_row(int row)
{
    std::string &shown = _shown[static_cast<std::size_t>(row)];
    if (shown == _row)
        return;
    write_csi(row + 1, 1, 'H');
    _out.append(_row);
    shown.assign(_row);
}

/**
 * @brief Собирает в @c _row байты строки текста для экрана.
 * @param text Текст.
 * @param line Номер строки.
 * @param from Начало выделения.
 * @param to Его конец; равен началу — выделения нет.
 * @param shift Сдвиг строки вбок, знаки (shift()); 0 — строка с начала.
 */
void moka::editor::view::make_text_row(const moka::editor::text &text, std::size_t line,
                                       moka::editor::position from, moka::editor::position to,
                                       int shift)
{
    const std::string_view chars = text.line(line);
    const std::size_t line_offset = text.offset(moka::editor::position{.line = line});
    const int width = moka::vt::utf8::length(chars);
    _row.clear();

    // Вид, с которым выведен последний знак: вид роли и инверсия
    // выделения. Строка начинается и кончается видом по умолчанию.
    std::string_view shown_style{};
    bool is_inverse = false;
    const auto set_style = [this, &shown_style, &is_inverse](std::string_view style, bool is_on)
    {
        if (style == shown_style && is_on == is_inverse)
            return;
        if (style == shown_style)
            _row.append(is_on ? moka::editor::p::INVERSE_ON : moka::editor::p::INVERSE_OFF);
        else
        {
            if (!shown_style.empty() || is_inverse)
                _row.append(moka::editor::p::RESET);
            _row.append(style);
            if (is_on)
                _row.append(moka::editor::p::INVERSE_ON);
        }
        shown_style = style;
        is_inverse = is_on;
    };

    int column = 0;
    if (shift > 0)
    {
        _row.append(moka::editor::p::MORE_LEFT);
        column = 1;
    }
    std::size_t byte = moka::editor::p::chars_end(chars, shift + column);
    while (byte < chars.size() && column < _columns)
    {
        if (column == _columns - 1 && width > shift + _columns)
        {
            set_style({}, false);
            _row.append(moka::editor::p::MORE_RIGHT);
            ++column;
            break;
        }
        const std::size_t next = moka::vt::utf8::next(chars, byte);
        const moka::editor::position at{.line = line, .byte = byte};
        const moka::editor::highlighter::role role = _highlighter
            ? _highlighter->role_at(line_offset + byte)
            : moka::editor::highlighter::role::plain;
        set_style(style(role), from <= at && at < to);
        _row.append(chars.substr(byte, next - byte));
        byte = next;
        ++column;
    }

    // Выделенный перевод строки — знакоместо за концом строки.
    const moka::editor::position end{.line = line, .byte = chars.size()};
    if (byte == chars.size() && column < _columns && line + 1 < text.line_count() && from <= end
        && end < to)
    {
        set_style({}, true);
        _row.push_back(' ');
        ++column;
    }
    set_style({}, false);
    if (column < _columns)
        _row.append(moka::editor::p::BLANK_ROW);
}

/**
 * @brief Собирает в @c _row строку в инверсии во всю ширину экрана: заголовок или сообщение.
 * @param left Начало строки, после пробела.
 * @param right Конец строки, перед пробелом; может быть пустым.
 */
void moka::editor::view::make_bar_row(std::string_view left, std::string_view right)
{
    _row.assign(moka::editor::p::INVERSE_ON);
    const int right_width = right.empty() ? 0 : moka::vt::utf8::length(right) + 1;
    const int room = std::max(0, _columns - right_width);
    int column = 0;
    moka::editor::p::append_chars(_row, " ", room, column);
    moka::editor::p::append_chars(_row, left, room, column);
    _row.append(static_cast<std::size_t>(room - column), ' ');
    column = room;
    moka::editor::p::append_chars(_row, right, _columns, column);
    _row.append(static_cast<std::size_t>(_columns - column), ' ');
    _row.append(moka::editor::p::INVERSE_OFF);
}

/**
 * @brief Находит сдвиг вбок строки с курсором: на сколько знаков она сдвинута.
 *
 * Сдвиг — кратный половине экрана, наименьший, при котором курсор стоит
 * над знаком строки или за её концом, а не над знаком « или ». Пока
 * курсор левее последнего столбца, строка не сдвигается.
 *
 * @param column Столбец курсора в строке, с 0.
 * @param width Длина строки, знаки.
 * @return Сдвиг, знаки.
 */
int moka::editor::view::shift(int column, int width) const
{
    const int step = std::max(1, _columns / 2);
    int shift = 0;
    while (true)
    {
        const int first = shift > 0 ? 1 : 0;
        const int place = column - shift;
        if (place >= first
            && (place <= _columns - 2 || (place == _columns - 1 && width <= shift + _columns)))
            return shift;
        shift += step;
    }
}

/**
 * @brief Выводит последовательность CSI с одним или двумя числами.
 * @param first Первое число.
 * @param second Второе число; 0 — его нет.
 * @param final_byte Последний байт.
 */
void moka::editor::view::write_csi(int first, int second, char final_byte)
{
    std::array<char, 32> bytes{'\x1b', '['};
    char *end = std::to_chars(bytes.data() + 2, bytes.data() + bytes.size(), first).ptr;
    if (second > 0)
    {
        *end++ = ';';
        end = std::to_chars(end, bytes.data() + bytes.size(), second).ptr;
    }
    *end++ = final_byte;
    _out.append(bytes.data(), static_cast<std::size_t>(end - bytes.data()));
}

/**
 * @brief Отдаёт накопленный вывод получателю.
 */
void moka::editor::view::flush()
{
    if (_out.empty())
        return;
    _output.write(_out);
    _out.clear();
}
