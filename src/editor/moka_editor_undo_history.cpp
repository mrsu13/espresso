/**
 * @file moka_editor_undo_history.h
 * @brief Объявление истории правок полноэкранного редактора moka::editor::undo_history.
 */

/**
 * @file moka_editor_undo_history.cpp
 * @brief История правок полноэкранного редактора: отмена и возврат.
 */

#include "moka_editor_undo_history.h"

#include "moka_editor_text.h"


/**
 * @class moka::editor::undo_history
 * @brief История правок полноэкранного редактора: шаги для отмены (Ctrl+Z) и возврата (Alt+Z).
 *
 * Каждый шаг — замена куска текста другим (step): так записываются и
 * набор, и удаление, и вставка, и отступ строк. Правки, сделанные
 * подряд одной операцией, сливаются в один шаг (record()): знаки, набранные
 * один за другим, знаки, стёртые Backspace справа налево, и знаки,
 * стёртые Delete на одном месте. Шаг закрывается, когда редактор делает
 * что-то другое (close()) — например, двигает курсор: следующая правка
 * начинает новый шаг.
 *
 * Отменённые шаги можно вернуть, пока не сделана новая правка: она их
 * отбрасывает. История помнит, при каком шаге текст сохранён (mark_saved()),
 * и по ней редактор знает, изменён ли текст. Память шагов ограничена:
 * сверх предела пропадают самые старые шаги.
 */


// Открытые

/**
 * @brief Создаёт пустую историю; текст в начале считается сохранённым.
 * @param capacity Сколько памяти могут занимать шаги, байты (@c moka::editor::UNDO_BYTES).
 */
moka::editor::undo_history::undo_history(std::size_t capacity)
    : _steps{}
    , _current{0}
    , _saved{0}
    , _bytes{0}
    , _capacity{capacity}
    , _is_open{false}
{
}

/**
 * @brief Записывает правку: кусок текста заменён другим.
 *
 * Отменённые шаги правка отбрасывает. Если последний шаг открыт и правка
 * продолжает его (той же операцией и вплотную к нему), она сливается с ним,
 * иначе становится новым шагом. Затем, если шаги заняли больше предела,
 * пропадают самые старые.
 *
 * @param operation Операция правки.
 * @param at Где начинается заменённый кусок.
 * @param removed Что было: пусто, если текст только вставлен.
 * @param inserted Что стало: пусто, если текст только удалён.
 * @param cursor_before Курсор до правки.
 * @param anchor_before Якорь выделения до правки.
 * @param cursor_after Курсор после правки.
 */
void moka::editor::undo_history::record(moka::editor::undo_history::operation operation,
                                        moka::editor::position at, std::string_view removed,
                                        std::string_view inserted,
                                        moka::editor::position cursor_before,
                                        moka::editor::position anchor_before,
                                        moka::editor::position cursor_after)
{
    if (_current < _steps.size())
    {
        for (std::size_t i = _current; i < _steps.size(); ++i)
            _bytes -= step_size(_steps[i]);
        _steps.erase(_steps.begin() + static_cast<std::ptrdiff_t>(_current), _steps.end());
        // Сохранённое состояние было среди отброшенных шагов.
        if (_saved != NO_SAVED && _saved > _current)
            _saved = NO_SAVED;
    }

    if (!merge(operation, at, removed, inserted, cursor_after))
    {
        _steps.push_back(moka::editor::undo_history::step{.at = at,
                                                          .removed = std::string{removed},
                                                          .inserted = std::string{inserted},
                                                          .cursor_before = cursor_before,
                                                          .anchor_before = anchor_before,
                                                          .cursor_after = cursor_after,
                                                          .operation = operation});
        _bytes += step_size(_steps.back());
        ++_current;
        _is_open = true;
    }
    trim();
}

/**
 * @brief Закрывает последний шаг: следующая правка начнёт новый.
 */
void moka::editor::undo_history::close()
{
    _is_open = false;
}

/**
 * @brief Берёт шаг для отмены.
 *
 * Отменяет шаг вызывающий: заменяет вставленный текст заменённым и ставит
 * курсор и якорь, какими они были до правки.
 *
 * @return Последний сделанный шаг или @c nullptr, если отменять нечего;
 *         действителен до следующей записи.
 */
const moka::editor::undo_history::step *moka::editor::undo_history::undo()
{
    if (_current == 0)
        return nullptr;
    _is_open = false;
    --_current;
    return &_steps[_current];
}

/**
 * @brief Берёт шаг для возврата.
 *
 * Возвращает шаг вызывающий: заменяет заменённый текст вставленным и ставит
 * курсор, каким он был после правки.
 *
 * @return Первый отменённый шаг или @c nullptr, если возвращать нечего;
 *         действителен до следующей записи.
 */
const moka::editor::undo_history::step *moka::editor::undo_history::redo()
{
    if (_current == _steps.size())
        return nullptr;
    _is_open = false;
    return &_steps[_current++];
}

/**
 * @brief Отмечает, что текст сохранён таким, каков он сейчас.
 *
 * Последний шаг закрывается: иначе следующий знак слился бы с ним, и
 * изменённый текст считался бы сохранённым.
 */
void moka::editor::undo_history::mark_saved()
{
    _saved = _current;
    _is_open = false;
}

/**
 * @brief Забывает все шаги и отдаёт их память; текст считается сохранённым.
 */
void moka::editor::undo_history::clear()
{
    _steps = std::vector<moka::editor::undo_history::step>{};
    _current = 0;
    _saved = 0;
    _bytes = 0;
    _is_open = false;
}


// Закрытые

/**
 * @brief Сливает правку с последним шагом, если она его продолжает.
 *
 * Знак сливается с набором, если стоит сразу за набранным текстом и
 * ничего не заменяет; стёртое Backspace — если кончается там, где
 * начинается стёртое шагом; стёртое Delete — если начинается на том же
 * месте.
 *
 * @param operation Операция правки.
 * @param at Где начинается заменённый кусок.
 * @param removed Что было.
 * @param inserted Что стало.
 * @param cursor_after Курсор после правки.
 * @return @c true, если правка слилась с шагом.
 */
bool moka::editor::undo_history::merge(moka::editor::undo_history::operation operation,
                                       moka::editor::position at, std::string_view removed,
                                       std::string_view inserted,
                                       moka::editor::position cursor_after)
{
    if (!_is_open || _steps.empty() || _current != _steps.size()
        || _steps.back().operation != operation)
        return false;
    moka::editor::undo_history::step &last = _steps.back();
    switch (operation)
    {
        case moka::editor::undo_history::operation::typing:
            if (!removed.empty() || at != moka::editor::text::advance(last.at, last.inserted))
                return false;
            last.inserted.append(inserted);
            _bytes += inserted.size();
            break;

        case moka::editor::undo_history::operation::backspace:
            if (!inserted.empty() || !last.inserted.empty()
                || moka::editor::text::advance(at, removed) != last.at)
                return false;
            last.removed.insert(0, removed);
            last.at = at;
            _bytes += removed.size();
            break;

        case moka::editor::undo_history::operation::deletion:
            if (!inserted.empty() || !last.inserted.empty() || at != last.at)
                return false;
            last.removed.append(removed);
            _bytes += removed.size();
            break;

        case moka::editor::undo_history::operation::other:
            return false;
    }
    last.cursor_after = cursor_after;
    return true;
}

/**
 * @brief Убирает самые старые шаги, пока шаги занимают больше предела.
 *
 * Последний шаг остаётся всегда. Если сохранённое состояние было до
 * убранного шага, его больше нет: текст будет считаться изменённым.
 */
void moka::editor::undo_history::trim()
{
    while (_bytes > _capacity && _steps.size() > 1)
    {
        _bytes -= step_size(_steps.front());
        _steps.erase(_steps.begin());
        --_current;
        if (_saved != NO_SAVED)
            _saved = _saved == 0 ? NO_SAVED : _saved - 1;
    }
}

/**
 * @brief Считает, сколько памяти занимает шаг.
 * @param step Шаг.
 * @return Сам шаг и его тексты, байты.
 */
std::size_t moka::editor::undo_history::step_size(const moka::editor::undo_history::step &step)
{
    return sizeof(moka::editor::undo_history::step) + step.removed.size() + step.inserted.size();
}
