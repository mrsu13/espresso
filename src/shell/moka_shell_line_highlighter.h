#pragma once

#include "moka_editor_dictionary.h"
#include "moka_editor_highlighter.h"
#include "moka_editor_theme.h"
#include "moka_non_copyable.h"
#include "moka_vt_config.h"
#include "moka_vt_highlight_source.h"
#include "moka_vt_style.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>


namespace moka::shell
{

class line_highlighter : moka::non_copyable, public moka::vt::highlight_source
{

public:

    line_highlighter();

    void set_dictionary(moka::editor::dictionary *dictionary);
    void start(const moka::editor::theme &theme, std::string_view base_style);
    void add_line(std::string_view line);
    void clear_lines();

    void highlight(std::string_view line, std::size_t cursor,
                   std::span<std::uint8_t> styles) override;
    std::string_view style(std::uint8_t number) const override;

private:

    /**
     * @brief Сколько байтов строк незаконченного определения хранится для разбора.
     *
     * Набранное в строке оболочки определение редко длиннее; строки сверх
     * предела не хранятся (add_line()).
     */
    static constexpr std::size_t MAX_LINES_BYTES = 1024;

    /** @brief Сколько имён, определённых в тексте, подсветка помнит без новой памяти. */
    static constexpr std::size_t RESERVED_NAMES = 32;

    /** @brief Подсветка синтаксиса — та же, что у полноэкранного редактора (раздел 8.1). */
    moka::editor::highlighter _highlighter;

    /** @brief Вид ролей подсветки — по числу цветов видеорежима; задаёт start(). */
    moka::editor::theme _theme;

    /** @brief Вид текста, с которым началась строка, — последовательность @c SGR, вид 0. */
    std::array<char, moka::vt::style::SGR_SIZE> _base_style;

    /** @brief Длина @c _base_style, байты. */
    std::size_t _base_style_length;

    /**
     * @brief Текст для разбора ff: строки незаконченного определения или комментария, каждая
     *        с LF, за ними строка, которую набирают, и нулевой байт.
     */
    std::array<char, MAX_LINES_BYTES + moka::vt::MAX_LINE_BYTES + 1> _text;

    /** @brief Сколько байтов @c _text занимают строки незаконченного определения. */
    std::size_t _lines_size;

    /** @brief Сколько байтов в @c _text всего — без нулевого байта. */
    std::size_t _text_size;

    /** @brief Не поместилась ли строка определения: тогда следующие уже не хранятся. */
    bool _is_full;

    /**
     * @brief Разобран ли @c _text: роли его строки известны.
     *
     * Пока набирают строку, словарь, вид и строки определения те же, и
     * разбор нужен, только когда меняется сама строка.
     */
    bool _is_scanned;
};

}
