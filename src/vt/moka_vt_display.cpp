/**
 * @file moka_vt_display.h
 * @brief Объявление вывода терминала на VGA moka::vt::display.
 */

/**
 * @file moka_vt_display.cpp
 * @brief Вывод терминала на VGA: видеорежимы, палитры, холст и шрифт.
 */

#include "moka_vt_display.h"

#include "moka_gfx_color.h"
#include "moka_log.h"
#include "moka_terminal_font.h"
#include "moka_vga_modelines.h"
#include "moka_vt_config.h"


#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <iterator>


/**
 * @class moka::vt::display
 * @brief Вывод терминала на VGA: видеоконтроллер, его холст и шрифт знакомест.
 *
 * Видеорежимы терминала — те, что проверены на плате: 640 × 480 с 16, 8, 4
 * и 2 цветами, 800 × 600 с 4 и 2 цветами, 1024 × 768 с 2 цветами в двух
 * развёртках. Палитра видеорежима: при 16 и 8 цветах — цвета ANSI, при 4 —
 * чёрный фон, светло-серый текст, жёлтый для выделения и красный для
 * ошибок, при 2 — чёрный и светло-серый.
 *
 * Знакоместо — знак шрифта Terminus 10 × 18, поэтому экран при 640 × 480 —
 * 64 × 26 знакомест, а под последней строкой остаются 12 неиспользуемых
 * точек.
 */


namespace
{

/** @brief Метка журнала файла: её берут макросы MOKA_LOGE … MOKA_LOGV (moka_log.h). */
constexpr const char *MOKA_LOG_TAG = "vt";

}


namespace moka::vt::p
{

/** @brief Видеоконтроллер, которым выводится видеорежим терминала. */
enum class driver
{
    /** @brief moka::vga::vga16_controller: 16 цветов. */
    vga16,

    /** @brief moka::vga::vga8_controller: 8 цветов. */
    vga8,

    /** @brief moka::vga::vga4_controller: 4 цвета. */
    vga4,

    /** @brief moka::vga::vga2_controller: 2 цвета. */
    vga2,
};

/** @brief Видеорежим терминала. */
struct video_mode
{
    /** @brief Видеоконтроллер. */
    moka::vt::p::driver driver = moka::vt::p::driver::vga16;

    /** @brief Модлайн развёртки (moka_vga_modelines.h). */
    const char *modeline = nullptr;

    /** @brief Название для списка видеорежимов. */
    const char *label = nullptr;
};

/** @brief Видеорежимы терминала; номер видеорежима — номер в этой таблице. */
constexpr moka::vt::p::video_mode VIDEO_MODES[] = {
    {moka::vt::p::driver::vga16, moka::vga::VGA_640X480_60HZ, "640x480, 16 colours"},
    {moka::vt::p::driver::vga8, moka::vga::VGA_640X480_60HZ, "640x480, 8 colours"},
    {moka::vt::p::driver::vga4, moka::vga::VGA_640X480_60HZ, "640x480, 4 colours"},
    {moka::vt::p::driver::vga2, moka::vga::VGA_640X480_60HZ, "640x480, 2 colours"},
    {moka::vt::p::driver::vga4, moka::vga::SVGA_800X600_60HZ, "800x600, 4 colours"},
    {moka::vt::p::driver::vga2, moka::vga::SVGA_800X600_60HZ, "800x600, 2 colours"},
    {moka::vt::p::driver::vga2, moka::vga::SVGA_1024X768_60HZ, "1024x768, 2 colours"},
    {moka::vt::p::driver::vga2, moka::vga::SVGA_1024X768_60HZ_RB,
     "1024x768 reduced blanking, 2 colours"},
};

/**
 * @brief Переводит цвет 0xRRGGBB в moka::gfx::rgb888.
 * @param rgb Цвет.
 * @return Тот же цвет.
 */
constexpr moka::gfx::rgb888 to_rgb888(std::uint32_t rgb)
{
    return moka::gfx::rgb888(static_cast<std::uint8_t>(rgb >> 16),
                             static_cast<std::uint8_t>(rgb >> 8), static_cast<std::uint8_t>(rgb));
}

/** @brief Палитра 16 и 8 цветов: цвета ANSI по порядку; 8-цветным режимам хватает первых восьми. */
constexpr std::array<moka::gfx::rgb888, 16> ANSI_PALETTE{
    moka::vt::p::to_rgb888(moka::vt::ANSI_COLORS[0]),
    moka::vt::p::to_rgb888(moka::vt::ANSI_COLORS[1]),
    moka::vt::p::to_rgb888(moka::vt::ANSI_COLORS[2]),
    moka::vt::p::to_rgb888(moka::vt::ANSI_COLORS[3]),
    moka::vt::p::to_rgb888(moka::vt::ANSI_COLORS[4]),
    moka::vt::p::to_rgb888(moka::vt::ANSI_COLORS[5]),
    moka::vt::p::to_rgb888(moka::vt::ANSI_COLORS[6]),
    moka::vt::p::to_rgb888(moka::vt::ANSI_COLORS[7]),
    moka::vt::p::to_rgb888(moka::vt::ANSI_COLORS[8]),
    moka::vt::p::to_rgb888(moka::vt::ANSI_COLORS[9]),
    moka::vt::p::to_rgb888(moka::vt::ANSI_COLORS[10]),
    moka::vt::p::to_rgb888(moka::vt::ANSI_COLORS[11]),
    moka::vt::p::to_rgb888(moka::vt::ANSI_COLORS[12]),
    moka::vt::p::to_rgb888(moka::vt::ANSI_COLORS[13]),
    moka::vt::p::to_rgb888(moka::vt::ANSI_COLORS[14]),
    moka::vt::p::to_rgb888(moka::vt::ANSI_COLORS[15]),
};

/** @brief Палитра 4 цветов: чёрный фон, светло-серый текст, жёлтый для выделения, красный для ошибок. */
constexpr std::array<moka::gfx::rgb888, 4> PALETTE_4{
    moka::gfx::rgb888(0x00, 0x00, 0x00),
    moka::gfx::rgb888(0xAA, 0xAA, 0xAA),
    moka::gfx::rgb888(0xFF, 0xFF, 0x55),
    moka::gfx::rgb888(0xAA, 0x00, 0x00),
};

/** @brief Палитра 2 цветов: чёрный фон и светло-серый текст. */
constexpr std::array<moka::gfx::rgb888, 2> PALETTE_2{
    moka::gfx::rgb888(0x00, 0x00, 0x00),
    moka::gfx::rgb888(0xAA, 0xAA, 0xAA),
};


/**
 * @brief Меняет цвет палитры видеоконтроллера — любого из тех, что с палитрой.
 *
 * Для std::visit(): у видеоконтроллеров с палитрой общего метода для этого
 * нет. Без видеоконтроллера ничего не делает.
 */
struct palette_setter
{
    /** @brief Номер цвета палитры. */
    int index = 0;

    /** @brief Новый цвет. */
    moka::gfx::rgb888 color{};

    /** @brief Видеоконтроллера нет: менять нечего. */
    void operator()(std::monostate) const {}

    /**
     * @brief Меняет цвет палитры и таблицу перевода цветов в номера.
     * @tparam T Видеоконтроллер с палитрой.
     * @param controller Видеоконтроллер.
     */
    template<typename T>
    void operator()(T &controller) const
    {
        controller.set_palette_item(index, color);
        controller.update_rgb2_palette_lut();
    }
};

/**
 * @brief Возвращает палитру видеоконтроллера.
 * @param driver Видеоконтроллер.
 * @return Цвета палитры по порядку.
 */
std::span<const moka::gfx::rgb888> palette_for(moka::vt::p::driver driver)
{
    switch (driver)
    {
        case moka::vt::p::driver::vga16:
            return moka::vt::p::ANSI_PALETTE;

        case moka::vt::p::driver::vga8:
            return std::span<const moka::gfx::rgb888>{moka::vt::p::ANSI_PALETTE}.first(8);

        case moka::vt::p::driver::vga4:
            return moka::vt::p::PALETTE_4;

        case moka::vt::p::driver::vga2:
            break;
    }
    return moka::vt::p::PALETTE_2;
}

}


// Открытые

/**
 * @brief Создаёт вывод с выключенным видеорежимом.
 */
moka::vt::display::display()
    : _controller{}
    , _base{nullptr}
    , _canvas{}
    , _font{moka::terminal_font::WIDTH,      moka::terminal_font::HEIGHT,
            moka::terminal_font::CODEPOINTS, moka::terminal_font::GLYPHS,
            moka::terminal_font::COUNT,      moka::terminal_font::FALLBACK}
    , _mode{-1}
    , _palette{}
    , _palette_size{0}
{
}

/**
 * @brief Останавливает вывод: видеоконтроллер сам вывод при уничтожении не останавливает.
 */
moka::vt::display::~display()
{
    stop();
}

/**
 * @brief Включает видеорежим.
 *
 * Прежний видеоконтроллер останавливается и уничтожается, новый
 * получает палитру видеорежима, а его холст очищается чёрным. Буфер
 * кадра оставляет в куче свободными @p heap_reserve байтов; если для
 * всего изображения памяти сверх них не хватает, изображение ниже
 * (moka::vga::vga_base_controller::set_heap_reserve()).
 *
 * @param mode Номер видеорежима, от 0 до mode_count() − 1.
 * @param heap_reserve Сколько байтов кучи оставить свободными.
 */
void moka::vt::display::set_mode(int mode, std::size_t heap_reserve)
{
    assert(mode >= 0 && mode < mode_count());
    stop();

    const moka::vt::p::video_mode &video_mode = moka::vt::p::VIDEO_MODES[mode];
    const std::span<const moka::gfx::rgb888> palette = moka::vt::p::palette_for(video_mode.driver);
    std::copy(palette.begin(), palette.end(), _palette.begin());
    _palette_size = palette.size();
    switch (video_mode.driver)
    {
        case moka::vt::p::driver::vga16:
            start<moka::vga::vga16_controller>(video_mode.modeline, heap_reserve,
                                               moka::vt::p::palette_for(video_mode.driver));
            break;

        case moka::vt::p::driver::vga8:
            start<moka::vga::vga8_controller>(video_mode.modeline, heap_reserve,
                                              moka::vt::p::palette_for(video_mode.driver));
            break;

        case moka::vt::p::driver::vga4:
            start<moka::vga::vga4_controller>(video_mode.modeline, heap_reserve,
                                              moka::vt::p::palette_for(video_mode.driver));
            break;

        case moka::vt::p::driver::vga2:
            start<moka::vga::vga2_controller>(video_mode.modeline, heap_reserve,
                                              moka::vt::p::palette_for(video_mode.driver));
            break;
    }
    _mode = mode;

    _canvas.emplace(_base);
    _canvas->set_brush_color(moka::gfx::color::black);
    _canvas->clear();

    MOKA_LOGD("VGA %s: %dx%d, %d colours.", video_mode.label, _canvas->width(), _canvas->height(),
              _base->colors_count());
}

/**
 * @brief Останавливает вывод и освобождает видеоконтроллер и его буфер кадра.
 *
 * Если вывод уже выключен, ничего не делает.
 */
void moka::vt::display::stop()
{
    if (!_base)
        return;
    _base->end();
    // Холст не должен пережить свой видеоконтроллер.
    _canvas.reset();
    _controller.emplace<std::monostate>();
    _base = nullptr;
    _mode = -1;
}

/**
 * @brief Возвращает ширину экрана в знакоместах.
 * @return Число столбцов; вывод должен быть включён.
 */
int moka::vt::display::columns() const
{
    return _canvas->width() / _font.width();
}

/**
 * @brief Возвращает высоту экрана в знакоместах.
 *
 * Не больше @c moka::vt::MAX_ROWS. Если памяти на буфер кадра не хватило,
 * видеоконтроллер уменьшает высоту изображения, и строк становится меньше.
 *
 * @return Число строк; вывод должен быть включён.
 */
int moka::vt::display::rows() const
{
    return std::min(_canvas->height() / _font.height(), moka::vt::MAX_ROWS);
}

/**
 * @brief Возвращает размер сетки знакомест видеорежима во всю его высоту.
 *
 * Столько знакомест будет на экране, если буфер кадра поместится
 * целиком; вывод для этого включать не нужно.
 *
 * @param mode Номер видеорежима, от 0 до mode_count() − 1.
 * @return Ширина — столбцы, высота — строки, не больше @c moka::vt::MAX_ROWS.
 */
moka::gfx::size moka::vt::display::grid_size(int mode) const
{
    assert(mode >= 0 && mode < mode_count());
    moka::vga::vga_timings timings{};
    const bool is_parsed = moka::vga::vga_base_controller::convert_modeline_to_timings(
        moka::vt::p::VIDEO_MODES[mode].modeline, &timings);
    assert(is_parsed);
    (void)is_parsed;
    return moka::gfx::size{timings.h_visible_area / _font.width(),
                           std::min(timings.v_visible_area / _font.height(), moka::vt::MAX_ROWS)};
}

/**
 * @brief Возвращает палитру текущего видеорежима.
 *
 * Видеорежим начинается с палитры по умолчанию (раздел 6.5 документа об
 * устройстве), а set_palette_color() меняет её цвета.
 *
 * @return Цвета палитры по порядку; вывод должен быть включён.
 */
std::span<const moka::gfx::rgb888> moka::vt::display::palette() const
{
    return std::span<const moka::gfx::rgb888>{_palette}.first(_palette_size);
}

/**
 * @brief Меняет цвет палитры текущего видеорежима.
 *
 * Буфер кадра хранит номера цветов палитры, поэтому всё, что нарисовано
 * этим цветом, сразу становится новым цветом. Плата показывает 64 цвета:
 * у каждого канала 4 уровня, и цвет становится ближайшим из них — таким
 * его и возвращает palette().
 *
 * @param index Номер цвета палитры, меньше palette().size().
 * @param color Новый цвет.
 */
void moka::vt::display::set_palette_color(int index, moka::gfx::rgb888 color)
{
    assert(index >= 0 && static_cast<std::size_t>(index) < _palette_size);
    // Канал в 2 разряда: 0, 85, 170 или 255.
    const moka::gfx::rgb888 shown{static_cast<std::uint8_t>((color.r >> 6) * 85),
                                  static_cast<std::uint8_t>((color.g >> 6) * 85),
                                  static_cast<std::uint8_t>((color.b >> 6) * 85)};
    _palette[static_cast<std::size_t>(index)] = shown;
    std::visit(moka::vt::p::palette_setter{.index = index, .color = shown}, _controller);
}

/**
 * @brief Возвращает число видеорежимов терминала.
 * @return Сколько видеорежимов в таблице.
 */
int moka::vt::display::mode_count()
{
    return static_cast<int>(std::size(moka::vt::p::VIDEO_MODES));
}

/**
 * @brief Возвращает название видеорежима.
 * @param mode Номер видеорежима, от 0 до mode_count() − 1.
 * @return Название, например «640x480, 4 colours».
 */
const char *moka::vt::display::mode_label(int mode)
{
    return moka::vt::p::VIDEO_MODES[mode].label;
}

/**
 * @brief Возвращает, сколько цветов в палитре видеорежима.
 *
 * По нему выбирают, чем различать текст, — например, подсветку
 * синтаксиса в полноэкранном редакторе.
 *
 * @param mode Номер видеорежима, от 0 до mode_count() − 1.
 * @return 16, 8, 4 или 2.
 */
int moka::vt::display::color_count(int mode)
{
    assert(mode >= 0 && mode < mode_count());
    return static_cast<int>(moka::vt::p::palette_for(moka::vt::p::VIDEO_MODES[mode].driver).size());
}


// Закрытые

/**
 * @brief Создаёт и запускает видеоконтроллер и задаёт ему палитру.
 *
 * Палитру видеоконтроллер получает после set_resolution(), которая
 * строит таблицу перевода цветов в номера цветов палитры для палитры по
 * умолчанию, поэтому таблица строится заново. Без этого 4-цветный режим
 * рисовал светло-серый текст красным: цвет получал номер «белого» из
 * палитры по умолчанию, а под этим номером в палитре терминала — красный.
 *
 * @tparam T Класс видеоконтроллера с палитрой.
 * @param modeline Модлайн развёртки.
 * @param heap_reserve Сколько байтов кучи оставить свободными.
 * @param palette Цвета палитры по порядку.
 */
template<typename T>
void moka::vt::display::start(const char *modeline, std::size_t heap_reserve,
                              std::span<const moka::gfx::rgb888> palette)
{
    T &controller = _controller.emplace<T>();
    controller.begin();
    controller.set_heap_reserve(heap_reserve);
    controller.set_resolution(modeline);
    for (std::size_t index = 0; index < palette.size(); ++index)
        controller.set_palette_item(static_cast<int>(index), palette[index]);
    controller.update_rgb2_palette_lut();
    _base = &controller;
}
