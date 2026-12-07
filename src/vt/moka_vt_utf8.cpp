/**
 * @file moka_vt_utf8.h
 * @brief Объявление действий над текстом UTF-8 moka::vt::utf8.
 */

/**
 * @file moka_vt_utf8.cpp
 * @brief Действия над текстом UTF-8: запись и чтение знака, шаг по знакам, проверка.
 */

#include "moka_vt_utf8.h"

#include "moka_vt_config.h"

#include <algorithm>


/**
 * @class moka::vt::utf8
 * @brief Действия над текстом UTF-8, которые нужны редактору строки, истории строк и
 *        полноэкранному редактору.
 *
 * Шаг по знакам и их счёт полагаются на то, что текст — правильный UTF-8:
 * знак начинается с любого байта, кроме продолжающего (0x80–0xBF). Такой
 * текст получается из кодов знаков (encode()), проверяется
 * is_printable_line() или читается по знакам (decode()); из любых байтов
 * его делает printable(). Один знак занимает одно знакоместо: знаков
 * двойной ширины и комбинируемых знаков в шрифте нет (раздел 6.1
 * документа об устройстве).
 */


namespace moka::vt::p
{

/**
 * @brief Сообщает, продолжающий ли это байт UTF-8.
 * @param byte Байт текста.
 * @return @c true для байтов 0x80–0xBF: знак с них не начинается.
 */
constexpr bool is_utf8_continuation(char byte)
{
    return (static_cast<std::uint8_t>(byte) & 0xC0) == 0x80;
}

}


// Открытые

/**
 * @brief Записывает знак в UTF-8.
 *
 * Половинка суррогатной пары и код больше U+10FFFF записываются как знак
 * замены U+FFFD.
 *
 * @param code_point Код знака.
 * @param bytes Куда записать байты.
 * @return Число записанных байтов, 1–4.
 */
int moka::vt::utf8::encode(std::uint32_t code_point, std::array<char, MAX_BYTES> &bytes)
{
    if (code_point > 0x10FFFF || (code_point >= 0xD800 && code_point <= 0xDFFF))
        code_point = moka::vt::REPLACEMENT_CHARACTER;

    if (code_point < 0x80)
    {
        bytes[0] = static_cast<char>(code_point);
        return 1;
    }
    if (code_point < 0x800)
    {
        bytes[0] = static_cast<char>(0xC0 | (code_point >> 6));
        bytes[1] = static_cast<char>(0x80 | (code_point & 0x3F));
        return 2;
    }
    if (code_point < 0x10000)
    {
        bytes[0] = static_cast<char>(0xE0 | (code_point >> 12));
        bytes[1] = static_cast<char>(0x80 | ((code_point >> 6) & 0x3F));
        bytes[2] = static_cast<char>(0x80 | (code_point & 0x3F));
        return 3;
    }
    bytes[0] = static_cast<char>(0xF0 | (code_point >> 18));
    bytes[1] = static_cast<char>(0x80 | ((code_point >> 12) & 0x3F));
    bytes[2] = static_cast<char>(0x80 | ((code_point >> 6) & 0x3F));
    bytes[3] = static_cast<char>(0x80 | (code_point & 0x3F));
    return 4;
}

/**
 * @brief Читает знак UTF-8.
 *
 * Испорченная запись — продолжающий байт без начала, недопустимый первый
 * байт, знак, оборванный концом текста или другим знаком, избыточная
 * запись (длиннее, чем нужно коду), половинка суррогатной пары и код
 * больше U+10FFFF.
 *
 * @param text Текст.
 * @param index Где начинается знак, байты; меньше длины @p text.
 * @param code_point Код знака; при испорченной записи не меняется.
 * @return Длина записи знака, 1–4 байта; 0 — запись испорчена.
 */
std::size_t moka::vt::utf8::decode(std::string_view text, std::size_t index,
                                   std::uint32_t &code_point)
{
    const std::uint8_t byte = static_cast<std::uint8_t>(text[index]);
    std::uint32_t value = 0;
    std::uint32_t min_code_point = 0;
    std::size_t count = 0;
    if (byte < 0x80)
        value = byte;
    else if (byte >= 0xC2 && byte <= 0xDF)
    {
        value = byte & 0x1F;
        min_code_point = 0x80;
        count = 1;
    }
    else if (byte >= 0xE0 && byte <= 0xEF)
    {
        value = byte & 0x0F;
        min_code_point = 0x800;
        count = 2;
    }
    else if (byte >= 0xF0 && byte <= 0xF4)
    {
        value = byte & 0x07;
        min_code_point = 0x10000;
        count = 3;
    }
    else
        return 0;

    if (index + count >= text.size())
        return 0;
    for (std::size_t i = 1; i <= count; ++i)
    {
        if (!moka::vt::p::is_utf8_continuation(text[index + i]))
            return 0;
        value = (value << 6) | (static_cast<std::uint8_t>(text[index + i]) & 0x3F);
    }
    if (value < min_code_point || value > 0x10FFFF || (value >= 0xD800 && value <= 0xDFFF))
        return 0;
    code_point = value;
    return count + 1;
}

/**
 * @brief Возвращает начало следующего знака.
 * @param text Текст UTF-8.
 * @param index Начало знака в @p text или его конец.
 * @return Начало следующего знака; в конце текста — его длина.
 */
std::size_t moka::vt::utf8::next(std::string_view text, std::size_t index)
{
    if (index >= text.size())
        return text.size();
    ++index;
    while (index < text.size() && moka::vt::p::is_utf8_continuation(text[index]))
        ++index;
    return index;
}

/**
 * @brief Возвращает начало предыдущего знака.
 * @param text Текст UTF-8.
 * @param index Начало знака в @p text или его конец.
 * @return Начало предыдущего знака; в начале текста — 0.
 */
std::size_t moka::vt::utf8::previous(std::string_view text, std::size_t index)
{
    if (index == 0)
        return 0;
    index = std::min(index, text.size()) - 1;
    while (index > 0 && moka::vt::p::is_utf8_continuation(text[index]))
        --index;
    return index;
}

/**
 * @brief Считает знаки.
 * @param text Текст UTF-8.
 * @return Число знаков — и знакомест, которые текст займёт на экране.
 */
int moka::vt::utf8::length(std::string_view text)
{
    int count = 0;
    for (const char byte : text)
    {
        if (!moka::vt::p::is_utf8_continuation(byte))
            ++count;
    }
    return count;
}

/**
 * @brief Сообщает, печатный ли знак.
 *
 * Не печатные — управляющие знаки C0 (0x00–0x1F), DEL и C1 (0x80–0x9F), а
 * также коды за пределами Unicode и половинки суррогатных пар.
 *
 * @param code_point Код знака.
 * @return @c true, если знак можно поставить в строку.
 */
bool moka::vt::utf8::is_printable(std::uint32_t code_point)
{
    return code_point >= 0x20 && !(code_point >= 0x7F && code_point <= 0x9F)
        && code_point <= 0x10FFFF && !(code_point >= 0xD800 && code_point <= 0xDFFF);
}

/**
 * @brief Проверяет, что текст — правильный UTF-8 из одних печатных знаков.
 *
 * Испорченная запись (decode()) делает текст неправильным, как и
 * управляющий знак (is_printable()).
 *
 * @param text Текст.
 * @return @c true, если текст можно показать и править как строку.
 */
bool moka::vt::utf8::is_printable_line(std::string_view text)
{
    std::size_t index = 0;
    while (index < text.size())
    {
        std::uint32_t code_point = 0;
        const std::size_t count = decode(text, index, code_point);
        if (count == 0 || !is_printable(code_point))
            return false;
        index += count;
    }
    return true;
}

/**
 * @brief Делает из любых байтов текст, который можно показать: правильный
 *        UTF-8 из одних печатных знаков.
 *
 * Знак, который не печатный (is_printable()), заменяется на @c ?, и каждый
 * байт испорченной записи (decode()) — тоже. Так выводят текст, который
 * пришёл извне и может быть каким угодно, — имя сети Wi-Fi, поля образа
 * прошивки: управлять терминалом он не может.
 *
 * @param bytes Байты.
 * @return Текст UTF-8 из печатных знаков.
 */
std::string moka::vt::utf8::printable(std::string_view bytes)
{
    std::string text;
    text.reserve(bytes.size());
    std::size_t index = 0;
    while (index < bytes.size())
    {
        std::uint32_t code_point = 0;
        const std::size_t count = decode(bytes, index, code_point);
        if (count == 0)
        {
            text += '?';
            ++index;
            continue;
        }
        if (is_printable(code_point))
            text.append(bytes.substr(index, count));
        else
            text += '?';
        index += count;
    }
    return text;
}
