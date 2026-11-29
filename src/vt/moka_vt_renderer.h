#pragma once

#include "moka_gfx_canvas.h"
#include "moka_gfx_font.h"
#include "moka_gfx_glyph_options.h"
#include "moka_gfx_rgb888.h"
#include "moka_non_copyable.h"
#include "moka_vt_cell.h"
#include "moka_vt_screen.h"
#include "moka_vt_style.h"

#include <array>
#include <span>


namespace moka::vt
{

class renderer : moka::non_copyable
{

public:

    renderer(moka::gfx::canvas &canvas, const moka::gfx::font &font,
             std::span<const moka::gfx::rgb888> palette);

    void draw(moka::vt::screen &screen, bool is_cursor_on);
    void invalidate();
    void set_palette(std::span<const moka::gfx::rgb888> palette);

private:

    void draw_cell(const moka::vt::cell &cell, int row, int column, bool is_cursor);
    void apply(const moka::gfx::rgb888 &pen, const moka::gfx::rgb888 &brush,
               moka::gfx::glyph_options options);

    /** @brief Холст видеорежима; живёт дольше рисования. */
    moka::gfx::canvas &_canvas;

    /** @brief Шрифт знакомест; его ширина и высота задают размер знакоместа на экране. */
    const moka::gfx::font &_font;

    /**
     * @brief Цвета ANSI 0–15, заменённые цветами палитры видеорежима: @c _colors[i] —
     *        цвет палитры номер @c _slots[i].
     *
     * Холсту передаются только цвета палитры, поэтому видеоконтроллеру не
     * приходится подбирать цвет самому.
     */
    std::array<moka::gfx::rgb888, 16> _colors;

    /**
     * @brief Номера цветов палитры для цветов ANSI 0–15: ближайшие в палитре, с которой
     *        видеорежим начался.
     *
     * Цвет палитры может смениться (set_palette()), а номер остаётся: так
     * всё, что было этим цветом, им и остаётся, только цвет другой.
     */
    std::array<std::size_t, 16> _slots;

    /** @brief Строка, где нарисован курсор; @c -1 — курсор не нарисован. */
    int _cursor_row;

    /** @brief Столбец, где нарисован курсор. */
    int _cursor_column;

    /** @brief Перерисовать при следующем draw() весь экран, а не только изменённые строки. */
    bool _is_invalid;

    /** @brief Известны ли цвета пера и кисти и параметры знаков, заданные холсту последними. */
    bool _is_state_known;

    /** @brief Цвет пера, заданный холсту последним. */
    moka::gfx::rgb888 _pen;

    /** @brief Цвет кисти, заданный холсту последним. */
    moka::gfx::rgb888 _brush;

    /** @brief Параметры знаков, заданные холсту последними. */
    moka::gfx::glyph_options _options;
};

}
