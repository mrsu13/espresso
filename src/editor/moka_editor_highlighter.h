#pragma once

#include "moka_editor_dictionary.h"
#include "moka_editor_text.h"
#include "moka_non_copyable.h"

// ff.h есть и у FatFs из ESP-IDF, поэтому главный заголовок ff — по пути
// от src/3rdparty.
#include <ff/src/ff.h>

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>


namespace moka::editor
{

class highlighter : moka::non_copyable
{

public:

    /** @brief Роль куска текста в подсветке синтаксиса: по ней тема выбирает его вид. */
    enum class role : std::uint8_t
    {
        /** @brief Без роли: пробелы между словами. */
        plain,

        /** @brief Комментарий и сигнатура области @c {. */
        comment,

        /** @brief Строковый литерал. */
        string,

        /** @brief Число. */
        number,

        /** @brief Слово управления или определяющее слово. */
        keyword,

        /** @brief Имя, которое определяет текст. */
        name,

        /** @brief Вход области @c {. */
        local,

        /** @brief Слово словаря или определённое текстом раньше. */
        word,

        /** @brief Слово, которого нет ни в словаре, ни в тексте раньше. */
        unknown,
    };

    highlighter();

    void set_dictionary(moka::editor::dictionary *dictionary);
    void invalidate();
    void update(const moka::editor::text &text, std::size_t first, std::size_t count);
    moka::editor::highlighter::role role_at(std::size_t offset) const;

private:

    static bool visit(void *context, const ff_piece_t *piece);
    void classify(const ff_piece_t &piece);
    moka::editor::highlighter::role word_role(std::string_view word);
    void mark(std::size_t start, std::size_t length, moka::editor::highlighter::role role);

    /** @brief Словарь Форта; @c nullptr — подсветки нет. */
    moka::editor::dictionary *_dictionary;

    /** @brief Текст, который разбирает update(); @c nullptr вне её. */
    const char *_text;

    /** @brief Где начинаются строки окна — первая из update(), байты от начала текста. */
    std::size_t _window_start;

    /** @brief Где кончаются строки окна, байты от начала текста. */
    std::size_t _window_end;

    /**
     * @brief Роли байтов окна: байт @c _window_start + @c i — роль @c _roles[i].
     *
     * Память служит каждой клавише: её размер — байты строк окна, и
     * update() её не отдаёт.
     */
    std::vector<moka::editor::highlighter::role> _roles;

    /**
     * @brief Имена, которые текст определил до разбираемого места: такое
     *        слово известно, хотя его ещё нет в словаре.
     *
     * Имена — куски текста, они действительны только во время update().
     */
    std::vector<std::string_view> _names;

    /** @brief Было ли предыдущим словом определяющее: следующее слово — новое имя. */
    bool _is_name_next;

    /** @brief Окно и текст последнего update() — верны ли роли. */
    bool _is_valid;

    /** @brief Номер правки текста при последнем update(). */
    std::uint32_t _revision;

    /** @brief Первая строка окна при последнем update(). */
    std::size_t _first;

    /** @brief Сколько строк было в окне при последнем update(). */
    std::size_t _count;
};

}
