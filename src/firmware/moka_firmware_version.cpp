/**
 * @file moka_firmware_version.h
 * @brief Объявление номера версии прошивки moka::firmware::version.
 */

/**
 * @file moka_firmware_version.cpp
 * @brief Номер версии прошивки: разбор и сравнение.
 */

#include "moka_firmware_version.h"

#include <cctype>
#include <charconv>
#include <iterator>
#include <system_error>


/**
 * @struct moka::firmware::version
 * @brief Номер версии прошивки — три числа через точку, из файла
 *        @c VERSION: @c 0.1.2.
 *
 * Версия прошивки — номер и через дефис коммит git, иногда с отметкой
 * @c -dirty: <tt>0.1.2-a3ab0db</tt> (раздел 7.9 документа об устройстве).
 * Упорядочить можно только номер: коммиты по хешу не сравнить. Поэтому
 * новее та прошивка, у которой номер больше, а две сборки с одним номером
 * равны, какими бы ни были их коммиты. Номера сравниваются по числам, от
 * первого: 0.10.0 новее 0.9.9.
 */

/**
 * @fn auto moka::firmware::version::operator<=>(const moka::firmware::version &other) const
 * @brief Сравнивает номера по числам, от первого.
 * @param other Другой номер.
 * @return Порядок номеров: @c major, затем @c minor, затем @c patch.
 */


// Открытые

/**
 * @brief Разбирает номер в начале версии.
 *
 * Номер — три числа из десятичных цифр через точку; за ним — конец текста
 * или суффикс: коммит после дефиса или метка сборки после плюса.
 *
 * @param text Версия: <tt>0.1.2-a3ab0db-dirty</tt>.
 * @return Номер; пусто, если версия начинается не с номера.
 */
std::optional<moka::firmware::version> moka::firmware::version::parse(std::string_view text)
{
    moka::firmware::version result;
    int *const numbers[] = {&result.major, &result.minor, &result.patch};
    const char *position = text.data();
    const char *const end = text.data() + text.size();
    for (std::size_t index = 0; index < std::size(numbers); ++index)
    {
        if (index > 0)
        {
            if (position == end || *position != '.')
                return std::nullopt;
            ++position;
        }
        // Только цифры: std::from_chars() принял бы и минус.
        if (position == end || !std::isdigit(static_cast<unsigned char>(*position)))
            return std::nullopt;
        const std::from_chars_result parsed = std::from_chars(position, end, *numbers[index]);
        if (parsed.ec != std::errc{})
            return std::nullopt;
        position = parsed.ptr;
    }
    if (position != end && *position != '-' && *position != '+')
        return std::nullopt;
    return result;
}
