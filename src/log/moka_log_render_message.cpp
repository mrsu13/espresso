/**
 * @file moka_log_render_message.h
 * @brief Объявление сборки текста сообщения moka::log::render_message().
 */

/**
 * @file moka_log_render_message.cpp
 * @brief Текст сообщения журнала из строки формата и значений записи.
 */

#include "moka_log_render_message.h"

#include "moka_log_p.h"

#include <bit>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <optional>
#include <string_view>


namespace moka::log::p
{

/** @brief Флаги описателя формата @c printf. */
constexpr std::string_view FORMAT_FLAGS = "-+ #0";

/** @brief Модификаторы длины описателя формата: их заменяет свой. */
constexpr std::string_view LENGTH_MODIFIERS = "hlLqjzt";

/** @brief Преобразования, которые берут значение. */
constexpr std::string_view CONVERSIONS = "diuoxXcspfFeEgGaA";

/**
 * @brief Читает значение как целое без знака.
 * @param value Значение: 4 или 8 байтов.
 * @return Число; у значения другой длины — пусто.
 */
std::optional<std::uint64_t> unsigned_value(const moka::log::value &value)
{
    if (value.size == 4)
        return moka::log::p::load_le<std::uint32_t>(value.data);
    if (value.size == 8)
        return moka::log::p::load_le<std::uint64_t>(value.data);
    return std::nullopt;
}

/**
 * @brief Читает значение как целое со знаком: 4 байта — со знаком 32
 *        разрядов.
 * @param value Значение: 4 или 8 байтов.
 * @return Число; у значения другой длины — пусто.
 */
std::optional<std::int64_t> signed_value(const moka::log::value &value)
{
    if (value.size == 4)
        return static_cast<std::int32_t>(moka::log::p::load_le<std::uint32_t>(value.data));
    if (value.size == 8)
        return static_cast<std::int64_t>(moka::log::p::load_le<std::uint64_t>(value.data));
    return std::nullopt;
}

/**
 * @brief Читает значение как вещественное число.
 * @param value Значение: 8 байтов @c double или 4 байта @c float.
 * @return Число; у значения другой длины — пусто.
 */
std::optional<double> real_value(const moka::log::value &value)
{
    if (value.size == 8)
        return std::bit_cast<double>(moka::log::p::load_le<std::uint64_t>(value.data));
    if (value.size == 4)
        return std::bit_cast<float>(moka::log::p::load_le<std::uint32_t>(value.data));
    return std::nullopt;
}

/**
 * @brief Добавляет к тексту аргумент, выведенный описателем формата.
 * @tparam T Тип аргумента — тот, что ждёт описатель.
 * @param text Текст.
 * @param spec Описатель формата: @c %, флаги, ширина, точность, длина и
 *        преобразование.
 * @param argument Аргумент.
 */
template<typename T>
void append_formatted(std::string &text, const std::string &spec, T argument)
{
    const int length = std::snprintf(nullptr, 0, spec.c_str(), argument);
    if (length <= 0)
        return;
    const std::size_t start = text.size();
    text.resize(start + static_cast<std::size_t>(length) + 1);
    std::snprintf(text.data() + start, static_cast<std::size_t>(length) + 1, spec.c_str(),
                  argument);
    text.resize(start + static_cast<std::size_t>(length));
}

}


/**
 * @brief Собирает текст сообщения из строки формата и значений записи.
 *
 * Текст строки формата переходит в сообщение как есть, а каждый описатель
 * формата берёт очередное значение и выводит его через @c snprintf —
 * собрать @c va_list заново в C нельзя. Флаги, ширина и точность
 * описателя остаются, ширина и точность @c * берут значение, как у
 * @c printf. Модификатор длины заменяется своим: целое выводится как
 * @c long @c long — со знаком или без, по преобразованию, — так значение
 * любой длины читается одинаково и на плате, и на ПК. @c %p выводит адрес
 * шестнадцатеричным числом с @c 0x. Значения, которого нет или длина
 * которого не подходит преобразованию, — <tt>?</tt>; описатель, которого
 * @c printf не знает, переходит в текст как есть.
 *
 * @param format Строка формата.
 * @param values Значения записи по порядку.
 * @param text Куда дописать сообщение.
 */
void moka::log::render_message(const char *format, std::span<const moka::log::value> values,
                               std::string &text)
{
    std::size_t next = 0;
    const auto take = [&values, &next]() -> const moka::log::value *
    { return next < values.size() ? &values[next++] : nullptr; };
    const auto take_count = [&take]() -> std::int64_t
    {
        const moka::log::value *const value = take();
        return value ? moka::log::p::signed_value(*value).value_or(0) : 0;
    };

    const char *at = format;
    while (*at)
    {
        if (*at != '%')
        {
            const char *const start = at;
            while (*at && *at != '%')
                ++at;
            text.append(start, at);
            continue;
        }
        if (at[1] == '%')
        {
            text += '%';
            at += 2;
            continue;
        }

        const char *const start = at++;
        std::string spec{"%"};
        while (*at && moka::log::p::FORMAT_FLAGS.find(*at) != std::string_view::npos)
            spec += *at++;
        if (*at == '*')
        {
            spec += std::to_string(take_count());
            ++at;
        }
        while (*at >= '0' && *at <= '9')
            spec += *at++;
        if (*at == '.')
        {
            spec += *at++;
            if (*at == '*')
            {
                spec += std::to_string(take_count());
                ++at;
            }
            while (*at >= '0' && *at <= '9')
                spec += *at++;
        }
        while (*at && moka::log::p::LENGTH_MODIFIERS.find(*at) != std::string_view::npos)
            ++at;

        const char conversion = *at;
        if (!conversion || moka::log::p::CONVERSIONS.find(conversion) == std::string_view::npos)
        {
            text.append(start, conversion ? at + 1 : at);
            if (conversion)
                ++at;
            continue;
        }
        ++at;

        const moka::log::value *const value = take();
        if (!value)
        {
            text += '?';
            continue;
        }
        switch (conversion)
        {
        case 'd':
        case 'i':
            if (const std::optional<std::int64_t> number = moka::log::p::signed_value(*value))
                moka::log::p::append_formatted(text, spec + "lld",
                                               static_cast<long long>(*number));
            else
                text += '?';
            break;
        case 'u':
        case 'o':
        case 'x':
        case 'X':
            if (const std::optional<std::uint64_t> number = moka::log::p::unsigned_value(*value))
                moka::log::p::append_formatted(text, spec + "ll" + conversion,
                                               static_cast<unsigned long long>(*number));
            else
                text += '?';
            break;
        case 'c':
            if (const std::optional<std::uint64_t> number = moka::log::p::unsigned_value(*value))
                moka::log::p::append_formatted(text, spec + 'c', static_cast<int>(*number));
            else
                text += '?';
            break;
        case 'p':
            if (const std::optional<std::uint64_t> number = moka::log::p::unsigned_value(*value))
                moka::log::p::append_formatted(text, std::string{"0x%llx"},
                                               static_cast<unsigned long long>(*number));
            else
                text += '?';
            break;
        case 's':
        {
            const std::string string{reinterpret_cast<const char *>(value->data), value->size};
            moka::log::p::append_formatted(text, spec + 's', string.c_str());
            break;
        }
        default:
            if (const std::optional<double> number = moka::log::p::real_value(*value))
                moka::log::p::append_formatted(text, spec + conversion, *number);
            else
                text += '?';
            break;
        }
    }
}
