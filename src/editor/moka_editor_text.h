#pragma once

#include "moka_editor_position.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>


namespace moka::editor
{

class text
{

public:

    text();

    void set(std::string_view data);
    void clear();
    inline std::string_view data() const;
    inline const char *c_str() const;
    inline std::size_t size() const;
    inline std::uint32_t revision() const;
    inline std::size_t line_count() const;
    std::string_view line(std::size_t index) const;
    std::string_view slice(moka::editor::position from, moka::editor::position to) const;
    moka::editor::position end() const;
    moka::editor::position clamp(moka::editor::position at) const;
    std::size_t offset(moka::editor::position at) const;
    moka::editor::position position_at(std::size_t offset) const;
    moka::editor::position insert(moka::editor::position at, std::string_view inserted);
    void erase(moka::editor::position from, moka::editor::position to);
    moka::editor::position next(moka::editor::position at) const;
    moka::editor::position previous(moka::editor::position at) const;
    moka::editor::position word_left(moka::editor::position at) const;
    moka::editor::position word_right(moka::editor::position at) const;
    int column(moka::editor::position at) const;
    moka::editor::position at_column(std::size_t line, int column) const;
    std::size_t indent(std::size_t line) const;

    static moka::editor::position advance(moka::editor::position at, std::string_view inserted);

private:

    void update_lines(std::size_t line);

    /** @brief Текст UTF-8: строки, разделённые LF; после последней строки LF нет. */
    std::string _data;

    /**
     * @brief Где начинается каждая строка, байты от начала @c _data.
     *
     * Первая строка — с 0, следующая — сразу за LF предыдущей; в пустом
     * тексте одна пустая строка. Таблицу обновляет каждая правка, начиная
     * со строки, где правка началась (update_lines()).
     */
    std::vector<std::size_t> _starts;

    /**
     * @brief Номер правки: растёт с каждым изменением текста.
     *
     * По нему подсветка синтаксиса знает, что текст тот же, и не
     * разбирает его заново.
     */
    std::uint32_t _revision;
};

}


// Реализация

// Открытые

/**
 * @brief Возвращает весь текст.
 * @return Строки, разделённые LF; действителен до следующей правки.
 */
std::string_view moka::editor::text::data() const
{
    return _data;
}

/**
 * @brief Возвращает весь текст строкой C — для разбора ff (ff_scan()).
 * @return Текст с нулевым байтом в конце; действителен до следующей правки.
 */
const char *moka::editor::text::c_str() const
{
    return _data.c_str();
}

/**
 * @brief Возвращает размер текста.
 * @return Байты UTF-8 вместе с переводами строк.
 */
std::size_t moka::editor::text::size() const
{
    return _data.size();
}

/**
 * @brief Возвращает номер правки текста.
 * @return Число, которое меняется с каждым изменением текста.
 */
std::uint32_t moka::editor::text::revision() const
{
    return _revision;
}

/**
 * @brief Возвращает число строк.
 * @return Не меньше 1: в пустом тексте одна пустая строка.
 */
std::size_t moka::editor::text::line_count() const
{
    return _starts.size();
}
