#pragma once

#include "moka_editor_position.h"
#include "moka_non_copyable.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>


namespace moka::editor
{

class undo_history : moka::non_copyable
{

public:

    /**
     * @brief Операция, которой сделана правка: правки, сделанные подряд одной операцией,
     *        сливаются в один шаг.
     */
    enum class operation
    {
        /** @brief Правка, которая всегда отдельный шаг: Enter, вставка, вырезка, отступ. */
        other,

        /** @brief Набор знака: знаки, набранные подряд один за другим, — один шаг. */
        typing,

        /** @brief Знак, стёртый Backspace: стёртые подряд справа налево — один шаг. */
        backspace,

        /** @brief Знак, стёртый Delete: стёртые подряд на одном месте — один шаг. */
        deletion,
    };

    /**
     * @brief Шаг истории: кусок текста, заменённый другим, и курсор до и после.
     *
     * Отмена шага возвращает на место заменённый текст, курсор и выделение,
     * какими они были до правки; возврат делает правку снова.
     */
    struct step
    {
        /** @brief Где начинается заменённый кусок. */
        moka::editor::position at{};

        /** @brief Что было в тексте: пусто, если текст только вставили. */
        std::string removed{};

        /** @brief Что стало: пусто, если текст только удалили. */
        std::string inserted{};

        /** @brief Курсор до правки. */
        moka::editor::position cursor_before{};

        /** @brief Якорь выделения до правки: выделение — от него до курсора. */
        moka::editor::position anchor_before{};

        /** @brief Курсор после правки; выделения после правки нет. */
        moka::editor::position cursor_after{};

        /** @brief Операция правки: по ней следующая правка может слиться с этой. */
        moka::editor::undo_history::operation operation =
            moka::editor::undo_history::operation::other;
    };

    explicit undo_history(std::size_t capacity);

    void record(moka::editor::undo_history::operation operation, moka::editor::position at,
                std::string_view removed, std::string_view inserted,
                moka::editor::position cursor_before, moka::editor::position anchor_before,
                moka::editor::position cursor_after);
    void close();
    const moka::editor::undo_history::step *undo();
    const moka::editor::undo_history::step *redo();
    void mark_saved();
    inline bool is_saved() const;
    void clear();

private:

    /** @brief Значение @c _saved, когда сохранённого состояния в истории больше нет. */
    static constexpr std::size_t NO_SAVED = static_cast<std::size_t>(-1);

    bool merge(moka::editor::undo_history::operation operation, moka::editor::position at,
               std::string_view removed, std::string_view inserted,
               moka::editor::position cursor_after);
    void trim();
    static std::size_t step_size(const moka::editor::undo_history::step &step);

    /** @brief Шаги от старого к новому; за @c _current — отменённые, их можно вернуть. */
    std::vector<moka::editor::undo_history::step> _steps;

    /**
     * @brief Сколько шагов сделано: undo() отменяет шаг @c _current − 1, redo()
     *        возвращает шаг @c _current.
     */
    std::size_t _current;

    /**
     * @brief Значение @c _current, при котором текст сохранён; @c NO_SAVED — такого больше нет.
     *
     * Сохранённое состояние пропадает, когда его шаг вытеснили старые
     * шаги или новая правка отбросила отменённые шаги, среди которых оно было.
     */
    std::size_t _saved;

    /** @brief Сколько памяти занимают шаги: их тексты и сами шаги, байты. */
    std::size_t _bytes;

    /** @brief Предел @c _bytes: сверх него пропадают самые старые шаги. */
    std::size_t _capacity;

    /**
     * @brief Может ли последний шаг ещё расти: следующая правка той же операцией сливается
     *        с ним.
     *
     * Шаг закрывают close(), отмена, возврат и сохранение.
     */
    bool _is_open;
};

}


// Реализация

// Открытые

/**
 * @brief Сообщает, сохранён ли текст: таков ли он, каким был при последнем mark_saved().
 * @return @c true, если с сохранения правки отменены или их не было.
 */
bool moka::editor::undo_history::is_saved() const
{
    return _current == _saved;
}
