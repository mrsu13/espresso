#pragma once

#include "moka_gfx_canvas.h"
#include "moka_gfx_font.h"
#include "moka_gfx_rgb888.h"
#include "moka_non_copyable.h"
#include "moka_vga_vga16_controller.h"
#include "moka_vga_vga2_controller.h"
#include "moka_vga_vga4_controller.h"
#include "moka_vga_vga8_controller.h"
#include "moka_vga_vga_base_controller.h"

#include <array>
#include <cstddef>
#include <optional>
#include <span>
#include <variant>


namespace moka::vt
{

class display : moka::non_copyable
{

public:

    display();
    ~display();

    void set_mode(int mode, std::size_t heap_reserve);
    void stop();

    inline int mode() const;
    inline bool is_on() const;
    inline moka::gfx::canvas &canvas();
    inline moka::gfx::bitmapped_display_controller *controller();
    inline const moka::gfx::font &font() const;
    int columns() const;
    int rows() const;
    moka::gfx::size grid_size(int mode) const;
    std::span<const moka::gfx::rgb888> palette() const;
    void set_palette_color(int index, moka::gfx::rgb888 color);

    static int mode_count();
    static const char *mode_label(int mode);
    static int color_count(int mode);

private:

    template<typename T>
    void start(const char *modeline, std::size_t heap_reserve,
               std::span<const moka::gfx::rgb888> palette);

    /**
     * @brief Видеоконтроллер текущего видеорежима; @c std::monostate — вывод выключен.
     *
     * Существует только один видеоконтроллер: при смене видеорежима прежний
     * останавливается и уничтожается, и лишь потом создаётся новый — двум
     * буферам кадра памяти не хватит.
     */
    std::variant<std::monostate, moka::vga::vga16_controller, moka::vga::vga8_controller,
                 moka::vga::vga4_controller, moka::vga::vga2_controller>
        _controller;

    /** @brief Тот же видеоконтроллер через его основу; @c nullptr, когда вывод выключен. */
    moka::vga::vga_base_controller *_base;

    /** @brief Холст видеоконтроллера; создаётся после него и уничтожается до него. */
    std::optional<moka::gfx::canvas> _canvas;

    /** @brief Шрифт знакомест — Unicode Terminus 10 × 18. */
    moka::gfx::font _font;

    /** @brief Номер текущего видеорежима в таблице; @c -1 — вывод выключен. */
    int _mode;

    /**
     * @brief Палитра текущего видеорежима: первые @c _palette_size цветов.
     *
     * Видеорежим начинается с палитры по умолчанию; set_palette_color()
     * меняет её цвета — такими, какими их показывает плата.
     */
    std::array<moka::gfx::rgb888, 16> _palette;

    /** @brief Сколько цветов в палитре текущего видеорежима: 16, 8, 4 или 2. */
    std::size_t _palette_size;
};

}


// Реализация

// Открытые

/**
 * @brief Возвращает номер текущего видеорежима.
 * @return Номер в таблице видеорежимов или @c -1, если вывод выключен.
 */
int moka::vt::display::mode() const
{
    return _mode;
}

/**
 * @brief Сообщает, включён ли вывод.
 * @return @c true, если видеорежим задан и не остановлен.
 */
bool moka::vt::display::is_on() const
{
    return _base != nullptr;
}

/**
 * @brief Возвращает холст текущего видеорежима.
 *
 * Действителен до смены видеорежима или остановки вывода.
 *
 * @return Холст; вывод должен быть включён.
 */
moka::gfx::canvas &moka::vt::display::canvas()
{
    return *_canvas;
}

/**
 * @brief Возвращает видеоконтроллер текущего видеорежима — для указателя мыши.
 *
 * Действителен до смены видеорежима или остановки вывода.
 *
 * @return Видеоконтроллер; @c nullptr, если вывод выключен.
 */
moka::gfx::bitmapped_display_controller *moka::vt::display::controller()
{
    return _base;
}

/**
 * @brief Возвращает шрифт знакомест.
 * @return Шрифт.
 */
const moka::gfx::font &moka::vt::display::font() const
{
    return _font;
}
