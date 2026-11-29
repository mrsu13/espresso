#pragma once


/**
 * @file
 * @brief Событие мыши moka::vt::mouse_event.
 */


#include <cstdint>


namespace moka::vt
{

/**
 * @brief Событие мыши: нажатие или отпускание кнопки, движение или поворот колеса — и где.
 *
 * Его собирает разборщик ввода (moka::vt::input_parser) из отчёта мыши
 * xterm в кодировке SGR — <tt>ESC [ < b ; x ; y M</tt>, а для отпускания
 * <tt>m</tt>. Такие отчёты шлёт терминал ПК, а на плате — сам терминал по
 * мыши PS/2, пока программа их просит (<tt>ESC [ ? 1002 h</tt> и
 * <tt>ESC [ ? 1006 h</tt>, раздел 6.3 документа об устройстве).
 */
struct mouse_event
{
    /** @brief Что случилось. */
    enum class event_type
    {
        /** @brief Кнопку нажали. */
        press,

        /** @brief Кнопку отпустили. */
        release,

        /** @brief Мышь сдвинулась; кнопка — та, которую держат, или никакая. */
        move,

        /** @brief Колесо повернули от себя. */
        wheel_up,

        /** @brief Колесо повернули к себе. */
        wheel_down,
    };

    /** @brief Кнопка мыши. */
    enum class mouse_button
    {
        /** @brief Никакая: движение без нажатой кнопки и колесо. */
        none,

        /** @brief Левая. */
        left,

        /** @brief Средняя — колесо, если его нажать. */
        middle,

        /** @brief Правая. */
        right,
    };

    bool operator==(const moka::vt::mouse_event &other) const = default;

    /** @brief Что случилось. */
    moka::vt::mouse_event::event_type type = moka::vt::mouse_event::event_type::move;

    /** @brief Кнопка события. */
    moka::vt::mouse_event::mouse_button button = moka::vt::mouse_event::mouse_button::none;

    /** @brief Столбец экрана под указателем, с 0. */
    int column = 0;

    /** @brief Строка экрана под указателем, с 0. */
    int row = 0;

    /**
     * @brief Клавиши-модификаторы, нажатые вместе с мышью: признаки
     *        @c moka::vt::key_event::SHIFT, @c ALT и @c CTRL.
     */
    std::uint32_t modifiers = 0;
};

}


// Реализация

// Открытые

/**
 * @fn bool moka::vt::mouse_event::operator==(const moka::vt::mouse_event &other) const
 * @brief Сравнивает события: всё ли в них одно и то же.
 * @param other Другое событие.
 * @return @c true, если совпадают и что случилось, и где, и с какими клавишами.
 */
