#pragma once


/**
 * @file
 * @brief Место в тексте полноэкранного редактора moka::editor::position.
 */


#include <compare>
#include <cstddef>


namespace moka::editor
{

/**
 * @brief Место в тексте редактора: строка и смещение в ней.
 *
 * Смещение — в байтах UTF-8 и указывает на начало знака или на конец
 * строки; место в конце строки стоит перед её переводом строки. Места
 * сравниваются по порядку в тексте: сначала строка, потом смещение, —
 * так из курсора и якоря выделения получаются начало и конец выделения.
 */
struct position
{
    std::strong_ordering operator<=>(const moka::editor::position &other) const = default;

    /** @brief Номер строки, с 0. */
    std::size_t line = 0;

    /** @brief Смещение в строке, байты: начало знака или длина строки. */
    std::size_t byte = 0;
};

}


// Реализация

// Открытые

/**
 * @fn std::strong_ordering moka::editor::position::operator<=>(const moka::editor::position &other) const
 * @brief Сравнивает места по порядку в тексте: сначала строки, затем смещения.
 * @param other Другое место.
 * @return Порядок мест; равны они, если совпадают и строка, и смещение.
 */
