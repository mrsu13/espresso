/**
 * @file moka_log_value_writer.h
 * @brief Объявление записи значений moka::log::value_writer.
 */

/**
 * @file moka_log_value_writer.cpp
 * @brief Аргументы вызова журнала — в значения записи.
 */

#include "moka_log_value_writer.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <limits>


/**
 * @class moka::log::value_writer
 * @brief Складывает аргументы вызова журнала в значения записи
 *        (moka::log::value).
 *
 * Значения пишутся по типу аргумента: целые — 4 или 8 байтов, вещественные
 * — 8 байтов @c double, указатели — их адрес, строки — их байты без
 * нулевого байта: указатель на строку вызывающего потом ничего бы не
 * значил. Значения указывают в буфер самой записи значений, поэтому она
 * не копируется. Места в записи на всё — @c VALUES_ROOM байтов вместе с
 * байтом длины у каждого значения: строка, которая не поместилась,
 * обрезается, а значения сверх места и сверх @c MAX_VALUES отбрасываются.
 * Как читать байты, скажет строка формата (moka::log::render_message()).
 */


// Открытые

/**
 * @brief Создаёт пустую запись значений.
 */
moka::log::value_writer::value_writer()
    : _bytes{}
    , _values{}
    , _used{0}
    , _count{0}
{
}

/**
 * @brief Добавляет строку — её байты, без нулевого байта.
 *
 * Длиннее места в записи строку не читают: у строки, которую выводят с
 * точностью (<tt>%.*s</tt>), нулевого байта может и не быть.
 *
 * @param text Строка; @c nullptr — пишется <tt>(null)</tt>, как у
 *        @c printf библиотеки C.
 */
void moka::log::value_writer::add(const char *text)
{
    if (!text)
        text = "(null)";
    add_bytes(reinterpret_cast<const std::uint8_t *>(text), strnlen(text, _bytes.size()), true);
}

/**
 * @brief Добавляет указатель — его адрес, как целое без знака.
 * @param pointer Указатель.
 */
void moka::log::value_writer::add(const void *pointer)
{
    const std::uintptr_t address = reinterpret_cast<std::uintptr_t>(pointer);
    std::array<std::uint8_t, sizeof(std::uint64_t)> bytes{};
    if constexpr (sizeof(address) <= 4)
    {
        moka::log::p::store_le(bytes.data(), static_cast<std::uint32_t>(address));
        add_bytes(bytes.data(), 4, false);
    }
    else
    {
        moka::log::p::store_le(bytes.data(), static_cast<std::uint64_t>(address));
        add_bytes(bytes.data(), 8, false);
    }
}

/**
 * @brief Возвращает значения.
 * @return Значения по порядку; живут, пока живёт запись значений.
 */
std::span<const moka::log::value> moka::log::value_writer::values() const
{
    return std::span<const moka::log::value>{_values}.first(_count);
}


// Закрытые

/**
 * @brief Добавляет значение из байтов.
 *
 * Значению нужен ещё байт длины. Строка, которой не хватило места,
 * обрезается; число, которому его не хватило, и любое значение сверх
 * @c MAX_VALUES отбрасываются.
 *
 * @param bytes Байты.
 * @param size Сколько байтов.
 * @param may_cut Значение можно обрезать: это строка.
 */
void moka::log::value_writer::add_bytes(const std::uint8_t *bytes, std::size_t size, bool may_cut)
{
    if (_count >= _values.size() || _used + 1 > _bytes.size())
        return;
    const std::size_t room = std::min<std::size_t>(_bytes.size() - _used - 1,
                                                   std::numeric_limits<std::uint8_t>::max());
    if (size > room)
    {
        if (!may_cut)
            return;
        size = room;
    }

    std::uint8_t *const data = _bytes.data() + _used;
    std::copy_n(bytes, size, data);
    _values[_count++] = moka::log::value{.size = static_cast<std::uint8_t>(size), .data = data};
    _used += 1 + size;
}
