#pragma once

#include "moka_editor_dictionary.h"
#include "moka_editor_highlighter.h"
#include "moka_editor_messages.h"
#include "moka_editor_position.h"
#include "moka_editor_text.h"
#include "moka_editor_theme.h"
#include "moka_editor_undo_history.h"
#include "moka_editor_view.h"
#include "moka_non_copyable.h"
#include "moka_vt_key_event.h"
#include "moka_vt_mouse_event.h"
#include "moka_vt_writer.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>


namespace moka::editor
{

class editor : moka::non_copyable
{

public:

    /** @brief Чем кончилась обработка клавиши: что делать вызывающему. */
    enum class result
    {
        /** @brief Текст правится дальше: вызывающему делать нечего. */
        editing,

        /** @brief Ctrl+S или F2: сохранить текст — text(). */
        save,

        /** @brief Ответ Y на вопрос при выходе: сохранить текст и, если сохранился, выйти. */
        save_and_quit,

        /** @brief Выйти: текст не изменён или его решили не сохранять (ответ N). */
        quit,

        /** @brief Ответ Y на вопрос вызывающего (ask()). */
        confirmed,
    };

    editor(moka::vt::writer &output, const moka::editor::messages &messages,
           std::string &clipboard);

    void set_dictionary(moka::editor::dictionary *dictionary);
    void set_theme(const moka::editor::theme &theme);
    void start(std::string_view title, std::string_view text, moka::editor::position cursor,
               int columns, int rows);
    void stop();
    moka::editor::editor::result feed(moka::vt::key_event key);
    moka::editor::editor::result feed(const moka::vt::mouse_event &event);
    void draw();
    inline std::string_view text() const;
    inline moka::editor::position cursor() const;
    inline moka::editor::position anchor() const;
    inline bool is_modified() const;
    void set_title(std::string_view title);
    void mark_saved(std::string_view message);
    void show_message(std::string_view message);
    void show_error(std::string_view message, moka::editor::position at);
    void ask(std::string_view question);

private:

    /** @brief Какой вопрос ждёт ответа в нижней строке. */
    enum class question
    {
        /** @brief Никакой: клавиши правят текст. */
        none,

        /** @brief Сохранить ли изменённый текст перед выходом (Esc). */
        quit,

        /** @brief Вопрос вызывающего (ask()). */
        confirm,
    };

    moka::editor::editor::result edit(moka::vt::key_event key, bool was_vertical, bool was_kill);
    moka::editor::editor::result answer(moka::vt::key_event key);
    void move_to(moka::editor::position target, bool is_selecting);
    void move_vertically(std::ptrdiff_t lines, bool is_selecting, bool was_vertical);
    bool replace(moka::editor::position from, moka::editor::position to, std::string_view inserted,
                 moka::editor::undo_history::operation operation);
    void type(std::string_view inserted, moka::editor::undo_history::operation operation);
    void erase(moka::editor::position from, moka::editor::position to,
               moka::editor::undo_history::operation operation);
    void kill(moka::editor::position from, moka::editor::position to, bool is_forward,
              bool was_kill);
    void copy();
    void cut();
    void new_line();
    void indent();
    void shift_lines(bool is_indent);
    void undo();
    void redo();
    inline bool has_selection() const;
    inline moka::editor::position selection_start() const;
    inline moka::editor::position selection_end() const;

    /** @brief Экран: рисует текст, заголовок и сообщение. */
    moka::editor::view _view;

    /** @brief Подсветка синтаксиса: роли байтов в окне экрана. */
    moka::editor::highlighter _highlighter;

    /** @brief Тексты для экрана на языке вызывающего. */
    moka::editor::messages _messages;

    /**
     * @brief Буфер обмена — и буфер удалённого: его наполняют Ctrl+C, Ctrl+X, Ctrl+K,
     *        Ctrl+U, Ctrl+W, Alt+D, а вставляют Ctrl+V и Ctrl+Y.
     *
     * Буфер — вызывающего и живёт дольше редактора: вырезанное в одном
     * слове вставляется в другое.
     */
    std::string &_clipboard;

    /** @brief Правимый текст. */
    moka::editor::text _text;

    /** @brief История правок для отмены и возврата; по ней видно, изменён ли текст. */
    moka::editor::undo_history _history;

    /** @brief Начало заголовка — имя слова. */
    std::string _title;

    /**
     * @brief Сообщение внизу экрана вместо подсказки; пустое — подсказка.
     *
     * Сообщение остаётся, пока текст не изменится: так ошибку можно
     * читать, двигая курсор по тексту.
     */
    std::string _message;

    /** @brief Вопрос, который ждёт ответа; его текст — в @c _message. */
    moka::editor::editor::question _question;

    /** @brief Курсор: начало знака или конец строки. */
    moka::editor::position _cursor;

    /** @brief Якорь выделения: выделено от него до курсора; равен курсору — выделения нет. */
    moka::editor::position _anchor;

    /**
     * @brief Столбец, к которому стремится курсор при движении по строкам.
     *
     * Запоминается при первом шаге вверх или вниз: короткая строка на
     * пути ставит курсор в свой конец, а следующая длинная — снова в этот
     * столбец.
     */
    int _goal_column;

    /** @brief Двигала ли курсор по строкам предыдущая клавиша: тогда @c _goal_column — прежний. */
    bool _was_vertical;

    /**
     * @brief Удаляла ли предыдущая клавиша текст в буфер: тогда удалённое следующей
     *        добавляется к нему.
     */
    bool _was_kill;

    /** @brief Держат ли левую кнопку мыши, нажатую в тексте: её движение выделяет. */
    bool _is_dragging;
};

}


// Реализация

// Открытые

/**
 * @brief Возвращает текст.
 * @return Строки, разделённые LF; действителен до следующей правки.
 */
std::string_view moka::editor::editor::text() const
{
    return _text.data();
}

/**
 * @brief Возвращает курсор.
 * @return Место курсора в тексте.
 */
moka::editor::position moka::editor::editor::cursor() const
{
    return _cursor;
}

/**
 * @brief Возвращает якорь выделения.
 * @return Место якоря; равно курсору — выделения нет.
 */
moka::editor::position moka::editor::editor::anchor() const
{
    return _anchor;
}

/**
 * @brief Сообщает, изменён ли текст с открытия или последнего сохранения.
 * @return @c true, если текст не такой, каким его сохранили.
 */
bool moka::editor::editor::is_modified() const
{
    return !_history.is_saved();
}


// Закрытые

/**
 * @brief Сообщает, выделен ли текст.
 * @return @c true, если якорь не на месте курсора.
 */
bool moka::editor::editor::has_selection() const
{
    return _anchor != _cursor;
}

/**
 * @brief Возвращает начало выделения.
 * @return Курсор или якорь — что раньше в тексте.
 */
moka::editor::position moka::editor::editor::selection_start() const
{
    return std::min(_cursor, _anchor);
}

/**
 * @brief Возвращает конец выделения.
 * @return Курсор или якорь — что позже в тексте.
 */
moka::editor::position moka::editor::editor::selection_end() const
{
    return std::max(_cursor, _anchor);
}
