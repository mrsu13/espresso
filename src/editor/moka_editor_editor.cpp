/**
 * @file moka_editor_editor.h
 * @brief Объявление полноэкранного редактора moka::editor::editor.
 */

/**
 * @file moka_editor_editor.cpp
 * @brief Полноэкранный редактор определений: клавиши, выделение, буфер обмена, отмена.
 */

#include "moka_editor_editor.h"

#include "moka_editor_config.h"
#include "moka_vt_controls.h"
#include "moka_vt_special_key.h"
#include "moka_vt_utf8.h"

#include <array>
#include <charconv>
#include <cstdint>


/**
 * @class moka::editor::editor
 * @brief Полноэкранный редактор текста определения (раздел 8 документа об устройстве).
 *
 * Редактор получает события клавиатуры (feed()) и рисует экран (draw())
 * через поток вывода — на альтернативном экране терминала, так что он
 * одинаково работает на мониторе и в терминале ПК. Сам он текст не
 * сохраняет: на Ctrl+S, F2 или ответ Y при выходе feed() отвечает
 * вызывающему, а тот компилирует текст и сообщает итог — mark_saved()
 * или show_error(). Рисовать вызывающий может реже, чем приходят клавиши:
 * например, только когда ввод иссяк.
 *
 * Движение по тексту и удаление — как в редакторе строки
 * (moka::vt::line_edit): по знакам и словам, Home и End, Ctrl+K, Ctrl+U,
 * Ctrl+W, Alt+D и Ctrl+Y; удаление на краю строки соединяет её с
 * соседней. Кроме того — движение по строкам и экранам, начало и конец
 * текста (раздел 8.2), Enter с отступом предыдущей строки, Tab и Shift+Tab
 * для отступа, выделение клавишами со Shift, буфер обмена (Ctrl+C, Ctrl+X,
 * Ctrl+V) и отмена с возвратом (Ctrl+Z, Alt+Z). Буфер обмена — тот же,
 * куда попадает удалённое: удалённое подряд несколькими клавишами
 * собирается в нём вместе, как в Emacs. Мышь (события
 * moka::vt::mouse_event) ставит курсор и выделяет текст, колесо
 * прокручивает окно.
 *
 * Текст — не больше @c moka::editor::MAX_TEXT_BYTES: правку, после которой
 * он стал бы длиннее, редактор не делает и сообщает об этом. Esc выходит,
 * а если текст изменён и не сохранён — сначала спрашивает, сохранить ли его.
 *
 * Синтаксис Форта подсвечивается, если вызывающий задал словарь
 * (set_dictionary()) и тему (set_theme()): тему выбирают по видеорежиму.
 */


namespace moka::editor::p
{

/**
 * @brief Возвращает значение события Ctrl+буква — управляющий знак 1–26.
 * @param letter Заглавная латинская буква.
 * @return Значение для сравнения с moka::vt::key_event::value().
 */
constexpr std::uint32_t ctrl_key(char letter)
{
    return static_cast<std::uint32_t>(letter - 'A' + 1);
}

/**
 * @brief Возвращает значение события знака с Alt.
 * @param code_point Код знака.
 * @return Значение для сравнения с moka::vt::key_event::value().
 */
constexpr std::uint32_t alt_key(std::uint32_t code_point)
{
    return moka::vt::key_event{code_point, moka::vt::key_event::ALT}.value();
}

/**
 * @brief Возвращает значение события особой клавиши.
 * @param key Особая клавиша.
 * @param modifiers Признаки moka::vt::key_event.
 * @return Значение для сравнения с moka::vt::key_event::value().
 */
constexpr std::uint32_t special_key_value(moka::vt::special_key key, std::uint32_t modifiers = 0)
{
    return moka::vt::key_event{key, modifiers}.value();
}

/** @brief Значение события Shift+Tab: отступ строк убрать. */
constexpr std::uint32_t BACK_TAB =
    moka::vt::key_event{moka::vt::HT, moka::vt::key_event::SHIFT}.value();

}


// Открытые

/**
 * @brief Создаёт редактор; текст открывает start().
 * @param output Куда выводить; должен жить дольше редактора.
 * @param messages Тексты для экрана; их строки должны жить дольше редактора.
 * @param clipboard Буфер обмена; должен жить дольше редактора.
 */
moka::editor::editor::editor(moka::vt::writer &output, const moka::editor::messages &messages,
                             std::string &clipboard)
    : _view{output}
    , _highlighter{}
    , _messages{messages}
    , _clipboard{clipboard}
    , _text{}
    , _history{moka::editor::UNDO_BYTES}
    , _title{}
    , _message{}
    , _question{moka::editor::editor::question::none}
    , _cursor{}
    , _anchor{}
    , _goal_column{0}
    , _was_vertical{false}
    , _was_kill{false}
    , _is_dragging{false}
{
    _view.set_highlighter(&_highlighter);
}

/**
 * @brief Задаёт словарь Форта для подсветки синтаксиса.
 * @param dictionary Словарь; должен жить дольше редактора; @c nullptr — без подсветки.
 */
void moka::editor::editor::set_dictionary(moka::editor::dictionary *dictionary)
{
    _highlighter.set_dictionary(dictionary);
}

/**
 * @brief Задаёт вид ролей подсветки синтаксиса.
 * @param theme Тема; её строки должны жить дольше редактора.
 */
void moka::editor::editor::set_theme(const moka::editor::theme &theme)
{
    _view.set_theme(theme);
}

/**
 * @brief Открывает текст: переходит на альтернативный экран; рисует экран draw().
 *
 * Текст становится таким, каким его можно показать и править
 * (moka::editor::text::set()), и считается сохранённым.
 *
 * @param title Начало заголовка — имя слова.
 * @param text Текст UTF-8; строки разделены LF.
 * @param cursor Где поставить курсор; место вне текста приводится к ближайшему.
 * @param columns Ширина экрана, знакоместа.
 * @param rows Высота экрана, строки.
 */
void moka::editor::editor::start(std::string_view title, std::string_view text,
                                 moka::editor::position cursor, int columns, int rows)
{
    _text.set(text);
    _history.clear();
    _title.assign(title);
    _message.clear();
    _question = moka::editor::editor::question::none;
    _cursor = _text.clamp(cursor);
    _anchor = _cursor;
    _goal_column = 0;
    _was_vertical = false;
    _was_kill = false;
    _is_dragging = false;
    _highlighter.invalidate();
    _view.start(columns, rows);
}

/**
 * @brief Закрывает текст: возвращается с альтернативного экрана и отдаёт память текста.
 */
void moka::editor::editor::stop()
{
    _view.stop();
    _text.clear();
    _history.clear();
    _title = std::string{};
    _message = std::string{};
}

/**
 * @brief Обрабатывает событие клавиатуры.
 *
 * Пока ждёт ответа вопрос — при выходе или вопрос вызывающего (ask()), —
 * клавиши отвечают на него: Y — да, N — нет, Esc — вернуться к правке;
 * остальные подают звонок.
 *
 * @param key Событие от moka::vt::input_parser.
 * @return Что делать вызывающему.
 */
moka::editor::editor::result moka::editor::editor::feed(moka::vt::key_event key)
{
    const bool was_vertical = _was_vertical;
    const bool was_kill = _was_kill;
    _was_vertical = false;
    _was_kill = false;
    if (_question != moka::editor::editor::question::none)
        return answer(key);
    return edit(key, was_vertical, was_kill);
}

/**
 * @brief Обрабатывает событие мыши.
 *
 * Нажатие левой кнопки в тексте ставит курсор под указатель, а со Shift —
 * тянет к нему выделение; движение с нажатой кнопкой выделяет текст от
 * места нажатия, а выше или ниже окна текста прокручивает окно на строку
 * к указателю. Шаг колеса прокручивает окно на @c moka::editor::WHEEL_LINES
 * строк, и курсор едет вместе с ним, как от PgUp и PgDn; при протяжке —
 * выделяя. Нажатие в заголовке и в сообщении, другие кнопки и мышь, пока
 * ждёт ответа вопрос, ничего не делают.
 *
 * @param event Событие от moka::vt::input_parser.
 * @return Всегда @c moka::editor::editor::result::editing: мышь ничего не
 *         просит у вызывающего.
 */
moka::editor::editor::result moka::editor::editor::feed(const moka::vt::mouse_event &event)
{
    const bool was_vertical = _was_vertical;
    _was_vertical = false;
    _was_kill = false;
    if (_question != moka::editor::editor::question::none)
        return moka::editor::editor::result::editing;

    const int rows = _view.text_rows();
    const bool is_left = event.button == moka::vt::mouse_event::mouse_button::left;
    switch (event.type)
    {
        case moka::vt::mouse_event::event_type::press:
            if (!is_left || event.row < 1 || event.row > rows)
                break;
            _is_dragging = true;
            move_to(_view.position_at(_text, _cursor, event.row, event.column),
                    (event.modifiers & moka::vt::key_event::SHIFT) != 0);
            break;

        case moka::vt::mouse_event::event_type::move:
            if (!_is_dragging || !is_left)
                break;
            if (event.row < 1)
                _view.scroll(-1);
            else if (event.row > rows)
                _view.scroll(1);
            move_to(_view.position_at(_text, _cursor, event.row, event.column), true);
            break;

        case moka::vt::mouse_event::event_type::release:
            if (is_left)
                _is_dragging = false;
            break;

        case moka::vt::mouse_event::event_type::wheel_up:
            _view.scroll(-moka::editor::WHEEL_LINES);
            move_vertically(-moka::editor::WHEEL_LINES, _is_dragging, was_vertical);
            break;

        case moka::vt::mouse_event::event_type::wheel_down:
            _view.scroll(moka::editor::WHEEL_LINES);
            move_vertically(moka::editor::WHEEL_LINES, _is_dragging, was_vertical);
            break;
    }
    return moka::editor::editor::result::editing;
}

/**
 * @brief Рисует экран.
 *
 * В заголовке — имя слова, признак изменений и место курсора: строка и
 * столбец, с 1. Внизу — вопрос или сообщение, а если их нет — подсказка.
 */
void moka::editor::editor::draw()
{
    std::array<char, 64> place{};
    std::size_t length = 0;
    if (is_modified() && !_messages.modified.empty())
    {
        length = std::min(_messages.modified.size(), place.size() - 32);
        std::copy_n(_messages.modified.data(), length, place.data());
        place[length++] = ' ';
        place[length++] = ' ';
    }
    char *const end = place.data() + place.size();
    char *next = std::to_chars(place.data() + length, end, _cursor.line + 1).ptr;
    *next++ = ':';
    next = std::to_chars(next, end, _text.column(_cursor) + 1).ptr;
    _view.set_title(_title,
                    std::string_view{place.data(), static_cast<std::size_t>(next - place.data())});

    if (_message.empty())
        _view.set_status(_messages.hint, 1);
    else
        _view.set_status(_message, moka::editor::MAX_STATUS_ROWS);
    // Подсветке нужно окно, каким его нарисует экран.
    _view.scroll_to(_text, _cursor);
    _highlighter.update(_text, _view.top(), static_cast<std::size_t>(_view.text_rows()));
    _view.draw(_text, _cursor, _anchor);
}

/**
 * @brief Меняет начало заголовка — например, когда текст определил слово с другим именем.
 * @param title Имя слова.
 */
void moka::editor::editor::set_title(std::string_view title)
{
    _title.assign(title);
}

/**
 * @brief Отмечает, что текст сохранён, и показывает сообщение об этом.
 *
 * Словарь после сохранения другой, и подсветка спрашивает его заново.
 *
 * @param message Сообщение; пустое — подсказка.
 */
void moka::editor::editor::mark_saved(std::string_view message)
{
    _history.mark_saved();
    _message.assign(message);
    // Сохранение определило слова: они больше не неизвестные.
    _highlighter.invalidate();
}

/**
 * @brief Показывает сообщение внизу экрана; оно остаётся до следующей правки.
 * @param message Сообщение; пустое — подсказка.
 */
void moka::editor::editor::show_message(std::string_view message)
{
    _message.assign(message);
}

/**
 * @brief Показывает ошибку в тексте и ставит курсор на её место.
 * @param message Сообщение об ошибке.
 * @param at Место ошибки; место вне текста приводится к ближайшему.
 */
void moka::editor::editor::show_error(std::string_view message, moka::editor::position at)
{
    _history.close();
    _cursor = _text.clamp(at);
    _anchor = _cursor;
    _message.assign(message);
}

/**
 * @brief Задаёт вопрос внизу экрана; ответ Y даст @c moka::editor::editor::result::confirmed.
 *
 * Ответы N и Esc возвращают к правке, остальные клавиши подают звонок.
 *
 * @param question Вопрос; он должен назвать ответы.
 */
void moka::editor::editor::ask(std::string_view question)
{
    _question = moka::editor::editor::question::confirm;
    _message.assign(question);
}


// Закрытые

/**
 * @brief Обрабатывает клавишу правки.
 *
 * Shift с особой клавишей движения двигает курсор, не трогая якорь, —
 * выделяет; без Shift движение снимает выделение.
 *
 * @param key Событие клавиатуры.
 * @param was_vertical Двигала ли курсор по строкам предыдущая клавиша.
 * @param was_kill Удаляла ли предыдущая клавиша текст в буфер.
 * @return Что делать вызывающему.
 */
moka::editor::editor::result moka::editor::editor::edit(moka::vt::key_event key, bool was_vertical,
                                                        bool was_kill)
{
    const bool is_shift = key.is_special() && (key.modifiers() & moka::vt::key_event::SHIFT) != 0;
    const std::uint32_t value = is_shift ? key.value() & ~moka::vt::key_event::SHIFT : key.value();
    switch (value)
    {
        case moka::editor::p::special_key_value(moka::vt::special_key::left):
        case moka::editor::p::ctrl_key('B'):
            move_to(_text.previous(_cursor), is_shift);
            break;

        case moka::editor::p::special_key_value(moka::vt::special_key::right):
        case moka::editor::p::ctrl_key('F'):
            move_to(_text.next(_cursor), is_shift);
            break;

        case moka::editor::p::special_key_value(moka::vt::special_key::left,
                                                moka::vt::key_event::CTRL):
        case moka::editor::p::alt_key('b'):
        case moka::editor::p::alt_key('B'):
            move_to(_text.word_left(_cursor), is_shift);
            break;

        case moka::editor::p::special_key_value(moka::vt::special_key::right,
                                                moka::vt::key_event::CTRL):
        case moka::editor::p::alt_key('f'):
        case moka::editor::p::alt_key('F'):
            move_to(_text.word_right(_cursor), is_shift);
            break;

        case moka::editor::p::special_key_value(moka::vt::special_key::home):
        case moka::editor::p::ctrl_key('A'):
            move_to(moka::editor::position{.line = _cursor.line, .byte = 0}, is_shift);
            break;

        case moka::editor::p::special_key_value(moka::vt::special_key::end):
        case moka::editor::p::ctrl_key('E'):
            move_to(moka::editor::position{.line = _cursor.line,
                                           .byte = _text.line(_cursor.line).size()},
                    is_shift);
            break;

        case moka::editor::p::special_key_value(moka::vt::special_key::home,
                                                moka::vt::key_event::CTRL):
            move_to(moka::editor::position{}, is_shift);
            break;

        case moka::editor::p::special_key_value(moka::vt::special_key::end,
                                                moka::vt::key_event::CTRL):
            move_to(_text.end(), is_shift);
            break;

        case moka::editor::p::special_key_value(moka::vt::special_key::up):
        case moka::editor::p::ctrl_key('P'):
            move_vertically(-1, is_shift, was_vertical);
            break;

        case moka::editor::p::special_key_value(moka::vt::special_key::down):
        case moka::editor::p::ctrl_key('N'):
            move_vertically(1, is_shift, was_vertical);
            break;

        case moka::editor::p::special_key_value(moka::vt::special_key::page_up):
        {
            // Окно и курсор сдвигаются на экран без одной строки: она остаётся видна.
            const std::ptrdiff_t page = std::max(1, _view.text_rows() - 1);
            _view.scroll(-page);
            move_vertically(-page, is_shift, was_vertical);
            break;
        }

        case moka::editor::p::special_key_value(moka::vt::special_key::page_down):
        {
            const std::ptrdiff_t page = std::max(1, _view.text_rows() - 1);
            _view.scroll(page);
            move_vertically(page, is_shift, was_vertical);
            break;
        }

        case moka::vt::DEL:
        case moka::vt::BS:
            if (has_selection())
                erase(selection_start(), selection_end(),
                      moka::editor::undo_history::operation::other);
            else if (_cursor != moka::editor::position{})
                erase(_text.previous(_cursor), _cursor,
                      moka::editor::undo_history::operation::backspace);
            break;

        case moka::editor::p::special_key_value(moka::vt::special_key::del):
        case moka::editor::p::ctrl_key('D'):
            if (has_selection())
                erase(selection_start(), selection_end(),
                      moka::editor::undo_history::operation::other);
            else if (_cursor != _text.end())
                erase(_cursor, _text.next(_cursor),
                      moka::editor::undo_history::operation::deletion);
            break;

        case moka::editor::p::ctrl_key('W'):
        case moka::editor::p::alt_key(moka::vt::DEL):
            kill(_text.word_left(_cursor), _cursor, false, was_kill);
            break;

        case moka::editor::p::alt_key('d'):
        case moka::editor::p::alt_key('D'):
            kill(_cursor, _text.word_right(_cursor), true, was_kill);
            break;

        case moka::editor::p::ctrl_key('K'):
        {
            // В конце строки удаляется её перевод строки: строки соединяются.
            const moka::editor::position end{.line = _cursor.line,
                                             .byte = _text.line(_cursor.line).size()};
            kill(_cursor, _cursor == end ? _text.next(_cursor) : end, true, was_kill);
            break;
        }

        case moka::editor::p::ctrl_key('U'):
        {
            const moka::editor::position start{.line = _cursor.line, .byte = 0};
            kill(_cursor == start ? _text.previous(_cursor) : start, _cursor, false, was_kill);
            break;
        }

        case moka::editor::p::ctrl_key('Y'):
        case moka::editor::p::ctrl_key('V'):
            if (_clipboard.empty())
                _view.bell();
            else
                type(_clipboard, moka::editor::undo_history::operation::other);
            break;

        case moka::editor::p::ctrl_key('C'):
            copy();
            break;

        case moka::editor::p::ctrl_key('X'):
            cut();
            break;

        case moka::vt::CR:
        case moka::vt::LF:
            new_line();
            break;

        case moka::vt::HT:
            indent();
            break;

        case moka::editor::p::BACK_TAB:
            shift_lines(false);
            break;

        case moka::editor::p::ctrl_key('Z'):
            undo();
            break;

        case moka::editor::p::alt_key('z'):
        case moka::editor::p::alt_key('Z'):
            redo();
            break;

        case moka::editor::p::ctrl_key('S'):
        case moka::editor::p::special_key_value(moka::vt::special_key::f2):
            _history.close();
            return moka::editor::editor::result::save;

        case moka::vt::ESC:
            if (!is_modified())
                return moka::editor::editor::result::quit;
            _question = moka::editor::editor::question::quit;
            _message.assign(_messages.quit_question);
            break;

        case moka::editor::p::ctrl_key('L'):
            _view.invalidate();
            break;

        default:
            if (!key.is_special() && key.modifiers() == 0
                && moka::vt::utf8::is_printable(key.code()))
            {
                std::array<char, moka::vt::utf8::MAX_BYTES> bytes{};
                const int count = moka::vt::utf8::encode(key.code(), bytes);
                type(std::string_view{bytes.data(), static_cast<std::size_t>(count)},
                     moka::editor::undo_history::operation::typing);
            }
            break;
    }
    return moka::editor::editor::result::editing;
}

/**
 * @brief Обрабатывает ответ на вопрос.
 * @param key Событие клавиатуры.
 * @return Для вопроса при выходе: Y — @c save_and_quit, N — @c quit; для
 *         вопроса вызывающего Y — @c confirmed; Esc, N на вопрос
 *         вызывающего и прочие клавиши — @c editing.
 */
moka::editor::editor::result moka::editor::editor::answer(moka::vt::key_event key)
{
    const std::uint32_t value = key.value();
    const bool is_yes = value == 'y' || value == 'Y';
    const bool is_no = value == 'n' || value == 'N';
    if (!is_yes && !is_no && value != moka::vt::ESC)
    {
        _view.bell();
        return moka::editor::editor::result::editing;
    }

    const moka::editor::editor::question asked = _question;
    _question = moka::editor::editor::question::none;
    _message.clear();
    if (asked == moka::editor::editor::question::quit)
    {
        if (is_yes)
            return moka::editor::editor::result::save_and_quit;
        if (is_no)
            return moka::editor::editor::result::quit;
        return moka::editor::editor::result::editing;
    }
    return is_yes ? moka::editor::editor::result::confirmed : moka::editor::editor::result::editing;
}

/**
 * @brief Ставит курсор; следующая правка начнёт новый шаг истории.
 * @param target Новое место курсора.
 * @param is_selecting @c true — якорь остаётся, и выделение тянется до
 *        курсора; @c false — выделение снимается.
 */
void moka::editor::editor::move_to(moka::editor::position target, bool is_selecting)
{
    _history.close();
    _cursor = target;
    if (!is_selecting)
        _anchor = target;
}

/**
 * @brief Двигает курсор на несколько строк вверх или вниз.
 *
 * Курсор встаёт в столбец, запомненный при первом шаге по строкам, или в
 * конец более короткой строки. Шаг вверх с первой строки ставит курсор в
 * начало текста, шаг вниз с последней — в конец.
 *
 * @param lines На сколько строк: меньше нуля — вверх.
 * @param is_selecting Выделять ли: якорь остаётся на месте.
 * @param was_vertical Двигала ли курсор по строкам предыдущая клавиша.
 */
void moka::editor::editor::move_vertically(std::ptrdiff_t lines, bool is_selecting,
                                           bool was_vertical)
{
    if (!was_vertical)
        _goal_column = _text.column(_cursor);
    _was_vertical = true;

    const std::size_t last = _text.line_count() - 1;
    moka::editor::position target{};
    if (lines < 0 && _cursor.line == 0)
        target = moka::editor::position{};
    else if (lines > 0 && _cursor.line == last)
        target = _text.end();
    else
    {
        const std::size_t line = lines < 0
            ? _cursor.line - std::min(_cursor.line, static_cast<std::size_t>(-lines))
            : std::min(last, _cursor.line + static_cast<std::size_t>(lines));
        target = _text.at_column(line, _goal_column);
    }
    move_to(target, is_selecting);
}

/**
 * @brief Заменяет кусок текста другим и ставит курсор за ним.
 *
 * Правка записывается в историю; выделение снимается, сообщение внизу
 * экрана пропадает. Если текст стал бы длиннее
 * @c moka::editor::MAX_TEXT_BYTES, ничего не меняется: звонок и
 * сообщение об этом.
 *
 * @param from Начало куска.
 * @param to Его конец.
 * @param inserted Новый текст, не из самого текста; пустой — кусок удаляется.
 * @param operation Операция правки — для слияния шагов истории.
 * @return @c false, если правка не сделана.
 */
bool moka::editor::editor::replace(moka::editor::position from, moka::editor::position to,
                                   std::string_view inserted,
                                   moka::editor::undo_history::operation operation)
{
    if (from == to && inserted.empty())
        return true;
    const std::size_t removed = _text.offset(to) - _text.offset(from);
    if (_text.size() - removed + inserted.size() > moka::editor::MAX_TEXT_BYTES)
    {
        _view.bell();
        _message.assign(_messages.too_long);
        return false;
    }
    const moka::editor::position end = moka::editor::text::advance(from, inserted);
    _history.record(operation, from, _text.slice(from, to), inserted, _cursor, _anchor, end);
    _text.erase(from, to);
    _text.insert(from, inserted);
    _cursor = end;
    _anchor = end;
    _message.clear();
    return true;
}

/**
 * @brief Вставляет текст на место курсора или вместо выделения.
 * @param inserted Текст, не из самого текста.
 * @param operation Операция правки — для слияния шагов истории.
 */
void moka::editor::editor::type(std::string_view inserted,
                                moka::editor::undo_history::operation operation)
{
    replace(selection_start(), selection_end(), inserted, operation);
}

/**
 * @brief Удаляет кусок текста.
 * @param from Начало куска.
 * @param to Его конец.
 * @param operation Операция правки — для слияния шагов истории.
 */
void moka::editor::editor::erase(moka::editor::position from, moka::editor::position to,
                                 moka::editor::undo_history::operation operation)
{
    replace(from, to, {}, operation);
}

/**
 * @brief Удаляет кусок текста в буфер обмена (Ctrl+K, Ctrl+U, Ctrl+W, Alt+D).
 *
 * Если предыдущая клавиша тоже удаляла в буфер, кусок добавляется к нему —
 * в конец при удалении вперёд, в начало при удалении назад; иначе буфер
 * заменяется куском.
 *
 * @param from Начало куска.
 * @param to Его конец.
 * @param is_forward Удаление вперёд, от курсора к концу текста.
 * @param was_kill Удаляла ли предыдущая клавиша текст в буфер.
 */
void moka::editor::editor::kill(moka::editor::position from, moka::editor::position to,
                                bool is_forward, bool was_kill)
{
    _was_kill = true;
    if (from == to)
        return;
    const std::string_view piece = _text.slice(from, to);
    if (!was_kill)
        _clipboard.assign(piece);
    else if (is_forward)
        _clipboard.append(piece);
    else
        _clipboard.insert(0, piece);
    erase(from, to, moka::editor::undo_history::operation::other);
}

/**
 * @brief Копирует выделение в буфер обмена (Ctrl+C); без выделения — звонок.
 */
void moka::editor::editor::copy()
{
    if (!has_selection())
    {
        _view.bell();
        return;
    }
    _clipboard.assign(_text.slice(selection_start(), selection_end()));
}

/**
 * @brief Вырезает выделение в буфер обмена (Ctrl+X); без выделения — звонок.
 */
void moka::editor::editor::cut()
{
    if (!has_selection())
    {
        _view.bell();
        return;
    }
    _clipboard.assign(_text.slice(selection_start(), selection_end()));
    erase(selection_start(), selection_end(), moka::editor::undo_history::operation::other);
}

/**
 * @brief Начинает новую строку с отступом прежней (Enter).
 *
 * Отступ — пробелы в начале строки, но не дальше курсора: Enter в
 * начале строки с отступом не удваивает его.
 */
void moka::editor::editor::new_line()
{
    const moka::editor::position start = selection_start();
    const std::size_t indent = std::min(_text.indent(start.line), start.byte);
    std::string inserted(1, '\n');
    inserted.append(indent, ' ');
    type(inserted, moka::editor::undo_history::operation::other);
}

/**
 * @brief Делает отступ (Tab).
 *
 * Без выделения или с выделением в одной строке вставляет пробелы до
 * следующего столбца, кратного @c moka::editor::TAB_WIDTH; выделение в
 * несколько строк сдвигает эти строки вправо (shift_lines()).
 */
void moka::editor::editor::indent()
{
    if (selection_start().line != selection_end().line)
    {
        shift_lines(true);
        return;
    }
    const int column = _text.column(selection_start());
    const int spaces = moka::editor::TAB_WIDTH - column % moka::editor::TAB_WIDTH;
    type(std::string(static_cast<std::size_t>(spaces), ' '),
         moka::editor::undo_history::operation::typing);
}

/**
 * @brief Сдвигает строки выделения — или строку курсора — на шаг отступа.
 *
 * Сдвиг вправо добавляет @c moka::editor::TAB_WIDTH пробелов в начало
 * каждой непустой строки, сдвиг влево (Shift+Tab) убирает столько же или
 * сколько есть. Строка, на начале которой кончается выделение, не
 * сдвигается. Курсор и выделение остаются на том же тексте, а в начале
 * строки — в начале; вся правка — один шаг истории.
 *
 * @param is_indent @c true — вправо, @c false — влево.
 */
void moka::editor::editor::shift_lines(bool is_indent)
{
    const moka::editor::position start = selection_start();
    const moka::editor::position end = selection_end();
    const std::size_t first = start.line;
    const std::size_t last = end.line > first && end.byte == 0 ? end.line - 1 : end.line;
    const std::size_t step = static_cast<std::size_t>(moka::editor::TAB_WIDTH);

    std::string block;
    for (std::size_t line = first; line <= last; ++line)
    {
        const std::string_view text = _text.line(line);
        if (!is_indent)
            block.append(text.substr(std::min(_text.indent(line), step)));
        else
        {
            if (!text.empty())
                block.append(step, ' ');
            block.append(text);
        }
        if (line < last)
            block.push_back('\n');
    }
    const moka::editor::position from{.line = first, .byte = 0};
    const moka::editor::position to{.line = last, .byte = _text.line(last).size()};
    if (block == _text.slice(from, to))
        return;

    // Где окажутся курсор и якорь: над тем же текстом, что сейчас, а
    // место в начале строки — в её начале, так что выделение целых строк
    // остаётся выделением целых строк.
    const auto shifted = [this, first, last, step, is_indent](moka::editor::position at)
    {
        if (at.line < first || at.line > last || at.byte == 0)
            return at;
        if (is_indent)
            at.byte += step;
        else
            at.byte -= std::min(at.byte, std::min(_text.indent(at.line), step));
        return at;
    };
    const moka::editor::position cursor = shifted(_cursor);
    const moka::editor::position anchor = shifted(_anchor);
    if (replace(from, to, block, moka::editor::undo_history::operation::other))
    {
        _cursor = cursor;
        _anchor = anchor;
    }
}

/**
 * @brief Отменяет последний шаг истории (Ctrl+Z); отменять нечего — звонок.
 *
 * Курсор и выделение становятся такими, какими были до правки.
 */
void moka::editor::editor::undo()
{
    const moka::editor::undo_history::step *const step = _history.undo();
    if (!step)
    {
        _view.bell();
        return;
    }
    _text.erase(step->at, moka::editor::text::advance(step->at, step->inserted));
    _text.insert(step->at, step->removed);
    _cursor = step->cursor_before;
    _anchor = step->anchor_before;
    _message.clear();
}

/**
 * @brief Возвращает отменённый шаг истории (Alt+Z); возвращать нечего — звонок.
 */
void moka::editor::editor::redo()
{
    const moka::editor::undo_history::step *const step = _history.redo();
    if (!step)
    {
        _view.bell();
        return;
    }
    _text.erase(step->at, moka::editor::text::advance(step->at, step->removed));
    _text.insert(step->at, step->inserted);
    _cursor = step->cursor_after;
    _anchor = step->cursor_after;
    _message.clear();
}
