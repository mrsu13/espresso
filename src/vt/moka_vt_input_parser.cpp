/**
 * @file moka_vt_input_parser.h
 * @brief Объявление разборщика ввода moka::vt::input_parser.
 */

/**
 * @file moka_vt_input_parser.cpp
 * @brief Разборщик ввода: байты от клавиатуры и терминала ПК — в события клавиатуры.
 */

#include "moka_vt_input_parser.h"

#include "moka_vt_controls.h"

#include <algorithm>
#include <cstddef>


/**
 * @class moka::vt::input_parser
 * @brief Разборщик потока ввода: собирает из байтов события клавиатуры moka::vt::key_event.
 *
 * Поток ввода — байты, какие шлёт терминал VT220 или xterm (раздел 6.3
 * документа об устройстве): знаки UTF-8, управляющие знаки и
 * последовательности особых клавиш. Разборщик понимает и варианты других
 * терминалов ПК: Home и End как <tt>ESC [1~</tt> и <tt>ESC [4~</tt> или
 * как <tt>ESC OH</tt> и <tt>ESC OF</tt>, F1–F4 как <tt>ESC [11~</tt> …
 * <tt>ESC [14~</tt>.
 *
 * Отчёт мыши xterm в кодировке SGR — <tt>ESC [ < b ; x ; y M</tt> или
 * <tt>m</tt> — становится событием мыши moka::vt::mouse_event: его
 * отдаёт не feed(), а take_mouse() сразу после него, так что тот, кому мышь
 * не нужна, её просто не берёт.
 *
 * Один байт даёт не больше одного события. ESC без продолжения — клавиша
 * Esc, но узнать это можно только по времени, поэтому тот, кто читает
 * ввод, ждёт продолжения не дольше @c moka::vt::ESCAPE_TIME_OUT_MS и тогда
 * вызывает time_out() (см. is_pending()). ESC перед знаком — признак Alt.
 * LF сразу после CR пропускается: на Enter терминалы ПК шлют то CR, то
 * CR LF. Испорченная запись UTF-8 отбрасывается, незнакомые
 * последовательности пропускаются целиком.
 */


namespace moka::vt::p
{

/** @brief Особая клавиша, последовательность которой кончается буквой: <tt>ESC [A</tt>, <tt>ESC OP</tt>. */
struct letter_key
{
    /** @brief Последний байт последовательности. */
    char letter = 0;

    /** @brief Клавиша. */
    moka::vt::special_key key = moka::vt::special_key::up;
};

/** @brief Особые клавиши с буквой в конце; у CSI и SS3 буквы одни и те же. */
constexpr letter_key LETTER_KEYS[] = {
    {'A', moka::vt::special_key::up},    {'B', moka::vt::special_key::down},
    {'C', moka::vt::special_key::right}, {'D', moka::vt::special_key::left},
    {'H', moka::vt::special_key::home},  {'F', moka::vt::special_key::end},
    {'P', moka::vt::special_key::f1},    {'Q', moka::vt::special_key::f2},
    {'R', moka::vt::special_key::f3},    {'S', moka::vt::special_key::f4},
};

/** @brief Особая клавиша с номером: <tt>ESC [номер~</tt>. */
struct tilde_key
{
    /** @brief Номер клавиши — первый параметр последовательности. */
    int number = 0;

    /** @brief Клавиша. */
    moka::vt::special_key key = moka::vt::special_key::up;
};

/** @brief Особые клавиши с номером, в том числе номера Home, End и F1–F4 у других терминалов. */
constexpr tilde_key TILDE_KEYS[] = {
    {1, moka::vt::special_key::home},    {2, moka::vt::special_key::insert},
    {3, moka::vt::special_key::del},     {4, moka::vt::special_key::end},
    {5, moka::vt::special_key::page_up}, {6, moka::vt::special_key::page_down},
    {7, moka::vt::special_key::home},    {8, moka::vt::special_key::end},
    {11, moka::vt::special_key::f1},     {12, moka::vt::special_key::f2},
    {13, moka::vt::special_key::f3},     {14, moka::vt::special_key::f4},
    {15, moka::vt::special_key::f5},     {17, moka::vt::special_key::f6},
    {18, moka::vt::special_key::f7},     {19, moka::vt::special_key::f8},
    {20, moka::vt::special_key::f9},     {21, moka::vt::special_key::f10},
    {23, moka::vt::special_key::f11},    {24, moka::vt::special_key::f12},
};

/** @brief Наибольшее значение параметра: больших номеров у клавиш нет, а переполнения не будет. */
constexpr int MAX_KEY_PARAM = 9999;

}


// Открытые

/**
 * @brief Создаёт разборщик в начальном состоянии.
 */
moka::vt::input_parser::input_parser()
    : _state{moka::vt::input_parser::state::ground}
    , _modifiers{0}
    , _code_point{0}
    , _min_code_point{0}
    , _utf8_remaining{0}
    , _params{-1, -1, -1}
    , _param_index{0}
    , _is_ignored{false}
    , _is_mouse{false}
    , _mouse{}
    , _is_after_cr{false}
{
}

/**
 * @brief Разбирает очередной байт ввода.
 *
 * Байт, закончивший отчёт мыши, события клавиатуры не даёт: событие мыши
 * отдаёт take_mouse().
 *
 * @param byte Байт.
 * @return Событие клавиатуры, если байт его закончил; иначе ничего.
 */
std::optional<moka::vt::key_event> moka::vt::input_parser::feed(std::uint8_t byte)
{
    _mouse.reset();
    switch (_state)
    {
        case moka::vt::input_parser::state::escape:
            return step_escape(byte);

        case moka::vt::input_parser::state::csi:
            return step_csi(byte);

        case moka::vt::input_parser::state::ss3:
            return step_ss3(byte);

        case moka::vt::input_parser::state::ground:
            break;
    }
    return step_ground(byte);
}

/**
 * @brief Заканчивает разбор, когда продолжения не дождались.
 *
 * ESC без продолжения — клавиша Esc, <tt>ESC [</tt> и <tt>ESC O</tt> —
 * Alt+[ и Alt+O. Начатые последовательность с параметрами и знак UTF-8
 * отбрасываются.
 *
 * @return Событие или ничего.
 */
std::optional<moka::vt::key_event> moka::vt::input_parser::time_out()
{
    const moka::vt::input_parser::state state = _state;
    const bool is_bare_csi = _params[0] < 0 && _param_index == 0 && !_is_ignored;
    start_ground();
    switch (state)
    {
        case moka::vt::input_parser::state::escape:
            return emit(moka::vt::key_event{moka::vt::ESC});

        case moka::vt::input_parser::state::csi:
            if (is_bare_csi)
                return emit(moka::vt::key_event{'[', moka::vt::key_event::ALT});
            return std::nullopt;

        case moka::vt::input_parser::state::ss3:
            return emit(moka::vt::key_event{'O', moka::vt::key_event::ALT});

        case moka::vt::input_parser::state::ground:
            break;
    }
    return std::nullopt;
}

/**
 * @brief Отдаёт отчёт мыши, который закончил последний feed().
 *
 * Отчёт отдаётся один раз; следующий feed() отбрасывает его, если его не забрали.
 *
 * @return Событие мыши или ничего, если последний байт отчёта мыши не закончил.
 */
std::optional<moka::vt::mouse_event> moka::vt::input_parser::take_mouse()
{
    std::optional<moka::vt::mouse_event> event = _mouse;
    _mouse.reset();
    return event;
}

/**
 * @brief Возвращает разборщик в начальное состояние; начатое отбрасывается.
 */
void moka::vt::input_parser::reset()
{
    start_ground();
    _is_after_cr = false;
    _mouse.reset();
}


// Закрытые

/**
 * @brief Разбирает байт вне последовательности: знак UTF-8, управляющий знак или ESC.
 *
 * Если продолжающий байт UTF-8 не пришёл, начатый знак отбрасывается, а
 * пришедший байт разбирается заново.
 *
 * @param byte Байт.
 * @return Событие или ничего.
 */
std::optional<moka::vt::key_event> moka::vt::input_parser::step_ground(std::uint8_t byte)
{
    if (_utf8_remaining > 0)
    {
        if ((byte & 0xC0) == 0x80)
        {
            _code_point = (_code_point << 6) | (byte & 0x3F);
            if (--_utf8_remaining > 0)
                return std::nullopt;
            const std::uint32_t modifiers = _modifiers;
            _modifiers = 0;
            const bool is_valid = _code_point >= _min_code_point && _code_point <= 0x10FFFF
                && (_code_point < 0xD800 || _code_point > 0xDFFF);
            if (!is_valid)
                return std::nullopt;
            return emit(moka::vt::key_event{_code_point, modifiers});
        }
        _utf8_remaining = 0;
        _modifiers = 0;
    }

    if (byte == moka::vt::ESC)
    {
        _state = moka::vt::input_parser::state::escape;
        return std::nullopt;
    }
    if (byte < 0x80)
    {
        const std::uint32_t modifiers = _modifiers;
        _modifiers = 0;
        return emit(moka::vt::key_event{byte, modifiers});
    }

    if (byte >= 0xC2 && byte <= 0xDF)
    {
        _code_point = byte & 0x1F;
        _min_code_point = 0x80;
        _utf8_remaining = 1;
    }
    else if (byte >= 0xE0 && byte <= 0xEF)
    {
        _code_point = byte & 0x0F;
        _min_code_point = 0x800;
        _utf8_remaining = 2;
    }
    else if (byte >= 0xF0 && byte <= 0xF4)
    {
        _code_point = byte & 0x07;
        _min_code_point = 0x10000;
        _utf8_remaining = 3;
    }
    else
        _modifiers = 0;
    return std::nullopt;
}

/**
 * @brief Разбирает байт после ESC.
 *
 * @c [ и @c O начинают последовательности CSI и SS3, второй ESC делает
 * первый клавишей Esc и сам ждёт продолжения, остальное — знак с Alt.
 *
 * @param byte Байт.
 * @return Событие или ничего.
 */
std::optional<moka::vt::key_event> moka::vt::input_parser::step_escape(std::uint8_t byte)
{
    _state = moka::vt::input_parser::state::ground;
    if (byte == '[' || byte == 'O')
    {
        _state =
            byte == '[' ? moka::vt::input_parser::state::csi : moka::vt::input_parser::state::ss3;
        _params = {-1, -1, -1};
        _param_index = 0;
        _is_ignored = false;
        _is_mouse = false;
        return std::nullopt;
    }
    if (byte == moka::vt::ESC)
    {
        _state = moka::vt::input_parser::state::escape;
        return emit(moka::vt::key_event{moka::vt::ESC});
    }
    if (byte < 0x80)
        return emit(moka::vt::key_event{byte, moka::vt::key_event::ALT});
    _modifiers = moka::vt::key_event::ALT;
    return step_ground(byte);
}

/**
 * @brief Разбирает байт последовательности CSI.
 *
 * Байт, которого в последовательности быть не может, — управляющий знак,
 * DEL или байт старше 0x7F — обрывает её и разбирается заново.
 *
 * @param byte Байт.
 * @return Событие, если последовательность закончилась и знакома; иначе ничего.
 */
std::optional<moka::vt::key_event> moka::vt::input_parser::step_csi(std::uint8_t byte)
{
    if (byte >= '0' && byte <= '9')
    {
        if (_param_index < static_cast<int>(_params.size()))
        {
            int &param = _params[static_cast<std::size_t>(_param_index)];
            param = std::min(std::max(param, 0) * 10 + (byte - '0'), moka::vt::p::MAX_KEY_PARAM);
        }
        return std::nullopt;
    }
    if (byte == ';')
    {
        ++_param_index;
        return std::nullopt;
    }
    // Отчёт мыши SGR: @c < сразу после <tt>ESC [</tt>.
    if (byte == '<' && _param_index == 0 && _params[0] < 0 && !_is_mouse && !_is_ignored)
    {
        _is_mouse = true;
        return std::nullopt;
    }
    if ((byte >= 0x20 && byte <= 0x2F) || (byte >= 0x3A && byte <= 0x3F))
    {
        _is_ignored = true;
        return std::nullopt;
    }

    _state = moka::vt::input_parser::state::ground;
    if (byte >= 0x40 && byte <= 0x7E)
    {
        if (_is_ignored)
            return std::nullopt;
        if (_is_mouse)
        {
            read_mouse(byte);
            return std::nullopt;
        }
        const std::optional<moka::vt::key_event> key = csi_key(byte);
        return key ? emit(*key) : std::nullopt;
    }
    return step_ground(byte);
}

/**
 * @brief Разбирает байт последовательности SS3: цифры признаков или последнюю букву.
 * @param byte Байт.
 * @return Событие, если последовательность закончилась и знакома; иначе ничего.
 */
std::optional<moka::vt::key_event> moka::vt::input_parser::step_ss3(std::uint8_t byte)
{
    if (byte >= '0' && byte <= '9')
    {
        _params[1] =
            std::min(std::max(_params[1], 0) * 10 + (byte - '0'), moka::vt::p::MAX_KEY_PARAM);
        return std::nullopt;
    }

    _state = moka::vt::input_parser::state::ground;
    for (const moka::vt::p::letter_key &key : moka::vt::p::LETTER_KEYS)
    {
        if (key.letter == static_cast<char>(byte))
            return emit(moka::vt::key_event{key.key, modifiers()});
    }
    if (byte >= 0x40 && byte <= 0x7E)
        return std::nullopt;
    return step_ground(byte);
}

/**
 * @brief Находит клавишу законченной последовательности CSI.
 * @param final_byte Последний байт последовательности.
 * @return Событие или ничего, если последовательность незнакома.
 */
std::optional<moka::vt::key_event> moka::vt::input_parser::csi_key(std::uint8_t final_byte) const
{
    if (final_byte == 'Z')
        return moka::vt::key_event{moka::vt::HT, moka::vt::key_event::SHIFT | modifiers()};

    if (final_byte == '~')
    {
        for (const moka::vt::p::tilde_key &key : moka::vt::p::TILDE_KEYS)
        {
            if (key.number == _params[0])
                return moka::vt::key_event{key.key, modifiers()};
        }
        return std::nullopt;
    }

    for (const moka::vt::p::letter_key &key : moka::vt::p::LETTER_KEYS)
    {
        if (key.letter == static_cast<char>(final_byte))
            return moka::vt::key_event{key.key, modifiers()};
    }
    return std::nullopt;
}

/**
 * @brief Возвращает признаки из второго параметра последовательности.
 *
 * Параметр — 1 плюс признаки: Shift — 1, Alt — 2, Ctrl — 4; Meta (8)
 * пропускается.
 *
 * @return Сумма признаков moka::vt::key_event.
 */
std::uint32_t moka::vt::input_parser::modifiers() const
{
    const int flags = _params[1] > 1 ? _params[1] - 1 : 0;
    return ((flags & 1) ? moka::vt::key_event::SHIFT : 0)
        | ((flags & 2) ? moka::vt::key_event::ALT : 0)
        | ((flags & 4) ? moka::vt::key_event::CTRL : 0);
}

/**
 * @brief Собирает событие мыши из законченного отчёта SGR.
 *
 * Первый параметр — кнопка (0 — левая, 1 — средняя, 2 — правая, 3 —
 * никакая) и признаки: 4 — Shift, 8 — Alt, 16 — Ctrl, 32 — движение,
 * 64 — колесо (64 — от себя, 65 — к себе); второй и третий — столбец и
 * строка, с 1. @c M — нажатие или движение, @c m — отпускание. Отчёт с
 * чем-то другим — без события.
 *
 * @param final_byte Последний байт отчёта.
 */
void moka::vt::input_parser::read_mouse(std::uint8_t final_byte)
{
    const int code = _params[0];
    if ((final_byte != 'M' && final_byte != 'm') || code < 0 || _params[1] < 1 || _params[2] < 1)
        return;

    moka::vt::mouse_event event{};
    event.column = _params[1] - 1;
    event.row = _params[2] - 1;
    event.modifiers = ((code & 4) ? moka::vt::key_event::SHIFT : 0)
        | ((code & 8) ? moka::vt::key_event::ALT : 0)
        | ((code & 16) ? moka::vt::key_event::CTRL : 0);
    constexpr moka::vt::mouse_event::mouse_button BUTTONS[] = {
        moka::vt::mouse_event::mouse_button::left, moka::vt::mouse_event::mouse_button::middle,
        moka::vt::mouse_event::mouse_button::right, moka::vt::mouse_event::mouse_button::none};
    const int number = code & 3;
    if (code & 64)
    {
        // Колесо вбок (66 и 67) редактору не нужно.
        if (number > 1)
            return;
        event.type = number == 0 ? moka::vt::mouse_event::event_type::wheel_up
                                 : moka::vt::mouse_event::event_type::wheel_down;
    }
    else
    {
        event.button = BUTTONS[number];
        if (code & 32)
            event.type = moka::vt::mouse_event::event_type::move;
        else
            event.type = final_byte == 'M' ? moka::vt::mouse_event::event_type::press
                                           : moka::vt::mouse_event::event_type::release;
    }
    _mouse = event;
}

/**
 * @brief Отдаёт событие; LF сразу после CR пропускается.
 * @param key Событие.
 * @return Событие или ничего, если это LF после CR.
 */
std::optional<moka::vt::key_event> moka::vt::input_parser::emit(moka::vt::key_event key)
{
    const bool is_lf_after_cr = _is_after_cr && key == moka::vt::key_event{moka::vt::LF};
    _is_after_cr = key == moka::vt::key_event{moka::vt::CR};
    if (is_lf_after_cr)
        return std::nullopt;
    return key;
}

/**
 * @brief Возвращается к разбору знаков: начатые последовательность и знак UTF-8 отбрасываются.
 */
void moka::vt::input_parser::start_ground()
{
    _state = moka::vt::input_parser::state::ground;
    _utf8_remaining = 0;
    _modifiers = 0;
}
