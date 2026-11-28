#pragma once

#include "moka_gfx_canvas.h"
#include "moka_gfx_font.h"
#include "moka_non_copyable.h"
#include "moka_ps2_mouse_status.h"
#include "moka_ps2_virtual_key_item.h"
#include "moka_sound_sound_generator.h"
#include "moka_vga_vga16_controller.h"
#include "moka_vga_vga2_controller.h"
#include "moka_vga_vga4_controller.h"
#include "moka_vga_vga8_controller.h"
#include "moka_vga_vga_controller.h"

#include <cstddef>
#include <optional>
#include <string>
#include <variant>


namespace moka
{

class board_test : moka::non_copyable
{

public:

    board_test(moka::sound::sound_generator &sound, std::size_t heap_reserve);
    ~board_test();

    void poll();
    void button_pressed();
    inline bool is_done() const;

private:

    int status_top() const;
    int paint_top() const;
    bool has_paint_area() const;
    bool row_visible(int row) const;
    bool clipping_test_fits() const;
    void set_video_mode(int index);
    void attach_mouse();
    void detach_mouse();
    void draw_screen();
    void draw_line(int row, const char *text);
    void show_keyboard();
    void show_key(const moka::ps2::virtual_key_item &item);
    void show_input();
    void show_mouse();
    void show_button();
    void show_sound();
    void show_memory();
    void show_help();
    void show_paint_color();
    void clear_paint_area();
    void paint(int x1, int y1, int x2, int y2);
    void draw_clipping_test();
    void on_key(const moka::ps2::virtual_key_item &item);
    void on_mouse(const moka::ps2::mouse_status &status);
    void check_devices();
    void play(int frequency, int duration_ms);

    /**
     * @brief Видеоконтроллер текущего видеорежима.
     *
     * Существует только контроллер текущего режима: set_video_mode()
     * останавливает его и создаёт на его месте контроллер нового режима,
     * так что память кадра, очередь примитивов и прерывание прежнего
     * освобождаются.
     */
    std::variant<moka::vga::vga16_controller, moka::vga::vga8_controller,
                 moka::vga::vga4_controller, moka::vga::vga2_controller, moka::vga::vga_controller>
        _display_storage;

    /** @brief Видеоконтроллер в _display_storage; @c nullptr, пока видеорежим не задан. */
    moka::vga::vga_base_controller *_display;

    /** @brief Холст для рисования на экране _display; создаётся заново при смене видеорежима. */
    std::optional<moka::gfx::canvas> _canvas;

    /** @brief Шрифт всего текста на экране: Terminus 10 × 18 (таблицы moka::terminal_font). */
    moka::gfx::font _font;

    /**
     * @brief Генератор звука, которым проверка пользуется, пока жива.
     *
     * Он чужой — например, терминала, который на это время приостановлен:
     * два генератора не могут работать сразу, потому что оба выводят звук
     * через модуль I2S0 и ЦАП.
     */
    moka::sound::sound_generator &_sound;

    /** @brief Строка, набранная на клавиатуре. */
    std::string _input;

    /** @brief Последнее полученное состояние мыши. */
    moka::ps2::mouse_status _mouse;

    /** @brief Форма звуковой волны: номер в таблице WAVEFORMS. */
    int _waveform;

    /** @brief Цвет рисования мышью: номер именованного цвета moka::gfx::color, от 0 до 15. */
    int _paint_color;

    /** @brief Сколько раз нажата кнопка K1. */
    int _presses;

    /** @brief Была ли клавиатура найдена при последней проверке. */
    bool _keyboard_found;

    /** @brief Была ли мышь найдена при последней проверке. */
    bool _mouse_found;

    /**
     * @brief Показана ли на поле для рисования проверка отсечения.
     *
     * Её рисует draw_clipping_test() по клавише F10 и убирает
     * clear_paint_area() — по F10 или правой кнопке мыши. От неё зависит
     * текст строки подсказки (show_help()).
     */
    bool _clipping_test_shown;

    /** @brief Нажата ли Esc: проверка закончена, и её можно уничтожить. */
    bool _is_done;

    /** @brief Номер текущего видеорежима в таблице видеорежимов (moka::p::DISPLAY_MODES). */
    int _video_mode;

    /** @brief Сколько байтов кучи оставляет свободными буфер кадра каждого видеорежима. */
    std::size_t _heap_reserve;
};

}


// Реализация

// Открытые

/**
 * @brief Сообщает, закончена ли проверка.
 * @return @c true, если нажата Esc.
 */
bool moka::board_test::is_done() const
{
    return _is_done;
}
