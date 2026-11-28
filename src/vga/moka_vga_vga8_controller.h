// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2019-2022 Fabrizio Di Vittorio.
// Изменено для Moka в 2026 г.


#pragma once


#include "moka_gfx_bitmap.h"
#include "moka_gfx_glyph.h"
#include "moka_gfx_glyph_options.h"
#include "moka_gfx_pixel_desc.h"
#include "moka_gfx_rect.h"
#include "moka_gfx_rgb888.h"
#include "moka_gfx_size.h"
#include "moka_vga_vga_paletted_controller.h"

#include <cstdint>


namespace moka::vga
{

class vga8_controller : public vga_paletted_controller
{

public:

    vga8_controller();
    ~vga8_controller();

    void read_screen(const moka::gfx::rect &rect, moka::gfx::rgb888 *dest_buf) override;
    void set_palette_item(int index, const moka::gfx::rgb888 &color);
    void direct_set_pixel(int x, int y, int value);

protected:

    void setup_default_palette() override;

private:

    void set_pixel_at(const moka::gfx::pixel_desc &pixel_desc,
                      moka::gfx::rect &update_rect) override;
    void draw_ellipse(const moka::gfx::size &size, moka::gfx::rect &update_rect) override;
    void clear(moka::gfx::rect &update_rect) override;
    void v_scroll(int scroll, moka::gfx::rect &update_rect) override;
    void h_scroll(int scroll, moka::gfx::rect &update_rect) override;
    void draw_glyph(const moka::gfx::glyph &glyph, moka::gfx::glyph_options glyph_options,
                    moka::gfx::rgb888 pen_color, moka::gfx::rgb888 brush_color,
                    moka::gfx::rect &update_rect) override;
    void invert_rect(const moka::gfx::rect &rect, moka::gfx::rect &update_rect) override;
    void copy_rect(const moka::gfx::rect &source, moka::gfx::rect &update_rect) override;
    void swap_fgbg(const moka::gfx::rect &rect, moka::gfx::rect &update_rect) override;
    void raw_draw_bitmap_native(int dest_x, int dest_y, const moka::gfx::bitmap *bitmap, int x1,
                                int y1, int x_count, int y_count) override;
    void raw_draw_bitmap_mask(int dest_x, int dest_y, const moka::gfx::bitmap *bitmap,
                              void *save_background, int x1, int y1, int x_count,
                              int y_count) override;
    void raw_draw_bitmap_rgba2222(int dest_x, int dest_y, const moka::gfx::bitmap *bitmap,
                                  void *save_background, int x1, int y1, int x_count,
                                  int y_count) override;
    void raw_draw_bitmap_rgba8888(int dest_x, int dest_y, const moka::gfx::bitmap *bitmap,
                                  void *save_background, int x1, int y1, int x_count,
                                  int y_count) override;
    void raw_fill_row(int y, int x1, int x2, moka::gfx::rgb888 color) override;
    void raw_fill_row(int y, int x1, int x2, std::uint8_t color_index);
    void raw_invert_row(int y, int x1, int x2);
    void raw_copy_row(int x1, int x2, int src_y, int dst_y);
    void swap_rows(int y_a, int y_b, int x1, int x2);
    void abs_draw_line(int x1, int y1, int x2, int y2, moka::gfx::rgb888 color) override;
    inline int bitmap_save_pixel_size() override;

    static void isr_handler(void *arg);

    /** @brief Сигналы VGA для каждой пары номеров цветов (6 разрядов): 2 байта пикселей. */
    volatile std::uint16_t *_packed_palette_index_pair_to_signals;
};

}


// Реализация

// Закрытые

/**
 * @brief Возвращает размер пикселя сохранённого под спрайтом фона.
 * @return 1 байт: номер цвета палитры.
 */
int moka::vga::vga8_controller::bitmap_save_pixel_size()
{
    return 1;
}
