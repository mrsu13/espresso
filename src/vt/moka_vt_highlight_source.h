#pragma once


/**
 * @file
 * @brief Источник подсветки строки moka::vt::highlight_source.
 */


#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <string_view>


namespace moka::vt
{

/**
 * @brief Источник подсветки синтаксиса: у него редактор строки спрашивает вид знаков строки.
 *
 * Вид — номер: 0 — вид текста, с которым началась строка, другие — свои
 * последовательности @c SGR поверх него (style()). Редактор строки
 * (moka::vt::line_edit::set_highlight_source()) спрашивает вид, когда
 * выводит строку заново целиком и когда вызывающий просит обновить
 * подсветку (moka::vt::line_edit::highlight()), и выводит заново только
 * знаки, вид которых изменился. Оболочка Форта подсвечивает слова Форта,
 * как полноэкранный редактор (раздел 7.4 документа об устройстве).
 */
class highlight_source
{

public:

    /** @brief Курсор, которого нет: строка набрана, и слова, которое ещё набирают, в ней нет. */
    static constexpr std::size_t NO_CURSOR = std::numeric_limits<std::size_t>::max();

    virtual ~highlight_source() = default;

    virtual void highlight(std::string_view line, std::size_t cursor,
                           std::span<std::uint8_t> styles) = 0;
    virtual std::string_view style(std::uint8_t number) const = 0;
};

}


// Реализация

// Открытые

/**
 * @fn void moka::vt::highlight_source::highlight(std::string_view line, std::size_t cursor, std::span<std::uint8_t> styles)
 * @brief Находит вид каждого байта строки.
 *
 * Все байты знака UTF-8 — одного вида. Слово у курсора — в котором он
 * стоит или сразу за которым, — ещё набирают, и источник может пока не
 * считать его ошибкой.
 *
 * @param line Строка UTF-8, не длиннее @c moka::vt::MAX_LINE_BYTES.
 * @param cursor Курсор в строке, байты; @c NO_CURSOR — строка набрана.
 * @param styles Куда записать номер вида каждого байта; размер — как у строки.
 */

/**
 * @fn std::string_view moka::vt::highlight_source::style(std::uint8_t number) const
 * @brief Возвращает последовательность @c SGR вида.
 *
 * Вид 0 — вид текста, с которым началась строка, — последовательность
 * задаёт целиком; ею редактор строки возвращается к нему после
 * подсвеченного знака. Другие виды выводятся после вида 0, поверх него.
 *
 * @param number Номер вида из highlight().
 * @return Последовательность; живёт, пока набирают строку.
 */
