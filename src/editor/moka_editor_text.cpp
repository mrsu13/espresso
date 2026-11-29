/**
 * @file moka_editor_text.h
 * @brief Объявление текста полноэкранного редактора moka::editor::text.
 */

/**
 * @file moka_editor_text.cpp
 * @brief Текст полноэкранного редактора: строки UTF-8 в одном буфере.
 */

#include "moka_editor_text.h"

#include "moka_editor_config.h"
#include "moka_vt_utf8.h"

#include <algorithm>
#include <cassert>
#include <cstdint>


/**
 * @class moka::editor::text
 * @brief Текст полноэкранного редактора: строки UTF-8 и места в них.
 *
 * Весь текст — один буфер: строки, разделённые LF, — и таблица начал
 * строк. Так место (moka::editor::position) переводится в смещение в
 * буфере сразу, кусок текста — просто часть буфера (slice()), а лишней
 * памяти на каждую строку нет. Правка сдвигает хвост буфера и обновляет
 * таблицу со своей строки; текст редактора — не больше
 * @c moka::editor::MAX_TEXT_BYTES, так что это быстро.
 *
 * В тексте только печатные знаки и LF: set() заменяет остальное.
 * Передвижения — по знакам UTF-8 и по словам, как в редакторе строки
 * (moka::vt::line_edit): слово — знаки между пробелами, и перевод строки
 * для слов — тоже пробел. Один знак занимает одно знакоместо, поэтому
 * столбец экрана — число знаков от начала строки (column()).
 */


namespace moka::editor::p
{

/** @brief Знак замены U+FFFD в UTF-8: им становятся испорченная запись и управляющие знаки. */
constexpr std::string_view REPLACEMENT = "\xEF\xBF\xBD";

/**
 * @brief Сообщает, разделяет ли байт слова: пробел или перевод строки.
 * @param byte Байт текста.
 * @return @c true для пробела и LF.
 */
constexpr bool is_separator(char byte)
{
    return byte == ' ' || byte == '\n';
}

}


// Открытые

/**
 * @brief Создаёт пустой текст: одну пустую строку.
 */
moka::editor::text::text()
    : _data{}
    , _starts{0}
    , _revision{0}
{
}

/**
 * @brief Заменяет весь текст.
 *
 * Текст становится таким, каким его можно показать и править: CR
 * пропадает (CR LF — просто перевод строки), табуляция становится
 * пробелами до следующего столбца, кратного @c moka::editor::TAB_WIDTH,
 * а испорченная запись UTF-8 (moka::vt::utf8::decode()) и остальные
 * управляющие знаки — знаком замены U+FFFD, по одному на байт записи или
 * на знак.
 *
 * @param data Текст UTF-8; строки разделены LF.
 */
void moka::editor::text::set(std::string_view data)
{
    _data.clear();
    _data.reserve(data.size());
    int column = 0;
    std::size_t index = 0;
    while (index < data.size())
    {
        const char byte = data[index];
        if (byte == '\r')
        {
            ++index;
            continue;
        }
        if (byte == '\n')
        {
            _data.push_back('\n');
            column = 0;
            ++index;
            continue;
        }
        if (byte == '\t')
        {
            const int spaces = moka::editor::TAB_WIDTH - column % moka::editor::TAB_WIDTH;
            _data.append(static_cast<std::size_t>(spaces), ' ');
            column += spaces;
            ++index;
            continue;
        }

        std::uint32_t code_point = 0;
        const std::size_t count = moka::vt::utf8::decode(data, index, code_point);
        if (count == 0 || !moka::vt::utf8::is_printable(code_point))
        {
            _data.append(moka::editor::p::REPLACEMENT);
            index += std::max<std::size_t>(count, 1);
        }
        else
        {
            _data.append(data.substr(index, count));
            index += count;
        }
        ++column;
    }
    update_lines(0);
}

/**
 * @brief Делает текст пустым и отдаёт его память.
 */
void moka::editor::text::clear()
{
    _data = std::string{};
    _starts = std::vector<std::size_t>{0};
    ++_revision;
}

/**
 * @brief Возвращает строку.
 * @param index Номер строки, меньше line_count().
 * @return Строка без перевода строки; действительна до следующей правки.
 */
std::string_view moka::editor::text::line(std::size_t index) const
{
    assert(index < _starts.size());
    const std::size_t start = _starts[index];
    const std::size_t end = index + 1 < _starts.size() ? _starts[index + 1] - 1 : _data.size();
    return std::string_view{_data}.substr(start, end - start);
}

/**
 * @brief Возвращает кусок текста между двумя местами.
 * @param from Начало куска.
 * @param to Его конец; не раньше @p from.
 * @return Кусок со всеми переводами строк внутри; действителен до следующей правки.
 */
std::string_view moka::editor::text::slice(moka::editor::position from,
                                           moka::editor::position to) const
{
    assert(from <= to);
    const std::size_t first = offset(from);
    return std::string_view{_data}.substr(first, offset(to) - first);
}

/**
 * @brief Возвращает конец текста.
 * @return Место в конце последней строки.
 */
moka::editor::position moka::editor::text::end() const
{
    const std::size_t last = _starts.size() - 1;
    return moka::editor::position{.line = last, .byte = _data.size() - _starts[last]};
}

/**
 * @brief Приводит место к ближайшему настоящему месту текста.
 *
 * Строка за последней становится последней, смещение за концом строки —
 * её концом, а смещение внутри знака UTF-8 — началом этого знака. Так
 * место ошибки, которое сообщил ff, становится местом курсора.
 *
 * @param at Место; может быть и вне текста.
 * @return Место в тексте.
 */
moka::editor::position moka::editor::text::clamp(moka::editor::position at) const
{
    const std::size_t index = std::min(at.line, _starts.size() - 1);
    const std::string_view text = line(index);
    std::size_t byte = std::min(at.byte, text.size());
    while (byte > 0 && byte < text.size() && (static_cast<std::uint8_t>(text[byte]) & 0xC0) == 0x80)
        --byte;
    return moka::editor::position{.line = index, .byte = byte};
}

/**
 * @brief Переводит место в смещение от начала текста.
 * @param at Место в тексте.
 * @return Смещение, байты.
 */
std::size_t moka::editor::text::offset(moka::editor::position at) const
{
    assert(at.line < _starts.size());
    assert(at.byte <= line(at.line).size());
    return _starts[at.line] + at.byte;
}

/**
 * @brief Переводит смещение от начала текста в место.
 * @param offset Смещение, байты, не больше size(); смещение LF — конец его строки.
 * @return Место.
 */
moka::editor::position moka::editor::text::position_at(std::size_t offset) const
{
    assert(offset <= _data.size());
    const std::vector<std::size_t>::const_iterator after =
        std::upper_bound(_starts.begin(), _starts.end(), offset);
    const std::size_t index = static_cast<std::size_t>(after - _starts.begin()) - 1;
    return moka::editor::position{.line = index, .byte = offset - _starts[index]};
}

/**
 * @brief Вставляет текст.
 * @param at Куда.
 * @param inserted Что: печатные знаки UTF-8 и LF, не из самого текста.
 * @return Место за вставленным текстом.
 */
moka::editor::position moka::editor::text::insert(moka::editor::position at,
                                                  std::string_view inserted)
{
    _data.insert(offset(at), inserted);
    update_lines(at.line);
    return advance(at, inserted);
}

/**
 * @brief Удаляет кусок текста.
 * @param from Начало куска.
 * @param to Его конец; не раньше @p from.
 */
void moka::editor::text::erase(moka::editor::position from, moka::editor::position to)
{
    assert(from <= to);
    const std::size_t first = offset(from);
    _data.erase(first, offset(to) - first);
    update_lines(from.line);
}

/**
 * @brief Возвращает место после знака: в конце строки — начало следующей.
 * @param at Место.
 * @return Следующее место; в конце текста — само место.
 */
moka::editor::position moka::editor::text::next(moka::editor::position at) const
{
    return position_at(moka::vt::utf8::next(_data, offset(at)));
}

/**
 * @brief Возвращает место перед знаком: в начале строки — конец предыдущей.
 * @param at Место.
 * @return Предыдущее место; в начале текста — само место.
 */
moka::editor::position moka::editor::text::previous(moka::editor::position at) const
{
    return position_at(moka::vt::utf8::previous(_data, offset(at)));
}

/**
 * @brief Находит начало слова слева: пробелы и переводы строк пропускаются, затем знаки слова.
 * @param at Откуда искать.
 * @return Начало слова; в начале текста — начало текста.
 */
moka::editor::position moka::editor::text::word_left(moka::editor::position at) const
{
    std::size_t index = offset(at);
    while (index > 0 && moka::editor::p::is_separator(_data[index - 1]))
        --index;
    while (index > 0 && !moka::editor::p::is_separator(_data[index - 1]))
        --index;
    return position_at(index);
}

/**
 * @brief Находит конец слова справа: пробелы и переводы строк пропускаются, затем знаки слова.
 * @param at Откуда искать.
 * @return Конец слова; в конце текста — конец текста.
 */
moka::editor::position moka::editor::text::word_right(moka::editor::position at) const
{
    std::size_t index = offset(at);
    while (index < _data.size() && moka::editor::p::is_separator(_data[index]))
        ++index;
    while (index < _data.size() && !moka::editor::p::is_separator(_data[index]))
        ++index;
    return position_at(index);
}

/**
 * @brief Возвращает столбец места: сколько знаков перед ним в строке.
 * @param at Место.
 * @return Столбец, с 0, — знакоместо от начала строки.
 */
int moka::editor::text::column(moka::editor::position at) const
{
    return moka::vt::utf8::length(line(at.line).substr(0, at.byte));
}

/**
 * @brief Находит место строки в заданном столбце.
 * @param line Номер строки.
 * @param column Столбец, с 0; за концом строки — её конец.
 * @return Место.
 */
moka::editor::position moka::editor::text::at_column(std::size_t line, int column) const
{
    const std::string_view text = this->line(line);
    std::size_t byte = 0;
    for (int i = 0; i < column && byte < text.size(); ++i)
        byte = moka::vt::utf8::next(text, byte);
    return moka::editor::position{.line = line, .byte = byte};
}

/**
 * @brief Возвращает отступ строки.
 * @param line Номер строки.
 * @return Сколько пробелов в начале строки.
 */
std::size_t moka::editor::text::indent(std::size_t line) const
{
    const std::string_view text = this->line(line);
    const std::size_t first = text.find_first_not_of(' ');
    return first == std::string_view::npos ? text.size() : first;
}

/**
 * @brief Возвращает место за текстом, вставленным в заданное место.
 *
 * Самого текста функция не меняет, поэтому по ней можно найти конец
 * вставки, которую уже сделали или ещё сделают, — например, при отмене.
 *
 * @param at Куда вставлен текст.
 * @param inserted Вставленный текст.
 * @return Место за ним.
 */
moka::editor::position moka::editor::text::advance(moka::editor::position at,
                                                   std::string_view inserted)
{
    const std::size_t last = inserted.rfind('\n');
    if (last == std::string_view::npos)
        return moka::editor::position{.line = at.line, .byte = at.byte + inserted.size()};
    const std::size_t lines =
        static_cast<std::size_t>(std::count(inserted.begin(), inserted.end(), '\n'));
    return moka::editor::position{.line = at.line + lines, .byte = inserted.size() - last - 1};
}


// Закрытые

/**
 * @brief Обновляет таблицу начал строк и номер правки после правки.
 * @param line Строка, с которой началась правка: начала строк до неё прежние.
 */
void moka::editor::text::update_lines(std::size_t line)
{
    ++_revision;
    _starts.resize(line + 1);
    std::size_t from = _starts[line];
    while (true)
    {
        const std::size_t newline = _data.find('\n', from);
        if (newline == std::string::npos)
            break;
        _starts.push_back(newline + 1);
        from = newline + 1;
    }
}
