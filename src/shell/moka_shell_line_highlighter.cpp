/**
 * @file moka_shell_line_highlighter.h
 * @brief Объявление подсветки строки оболочки moka::shell::line_highlighter.
 */

/**
 * @file moka_shell_line_highlighter.cpp
 * @brief Подсветка синтаксиса Форта в редакторе строки оболочки.
 */

#include "moka_shell_line_highlighter.h"

#include <algorithm>
#include <cassert>


/**
 * @class moka::shell::line_highlighter
 * @brief Подсветка синтаксиса Форта в редакторе строки оболочки — источник подсветки
 *        moka::vt::highlight_source (раздел 7.4 документа об устройстве).
 *
 * Роли знаков находит та же подсветка, что в полноэкранном редакторе
 * (moka::editor::highlighter), со словарём ff, а их вид даёт та же тема,
 * выбранная по видеорежиму (start()). Номер вида — номер роли; роль, вид
 * которой в теме пустой, — вид 0, вид текста, с которым началась строка:
 * так редактор строки не выводит знаки заново, когда меняется только
 * невидимая роль.
 *
 * Строки незаконченного определения или комментария — после них ff ждёт
 * продолжения — оболочка отдаёт сюда (add_line()), и строка, которую
 * набирают, разбирается вместе с ними: комментарий @c ( или область
 * @c {, открытые выше, продолжаются в ней, а имена, определённые выше,
 * известны. Когда ff ждёт новую строку вне определения, оболочка их
 * забывает (clear_lines()).
 *
 * Слово у курсора ещё набирают: пока курсор в нём или сразу за ним, оно не
 * подсвечивается как неизвестное — иначе каждое слово краснело бы, пока
 * его набирают.
 */


// Открытые

/**
 * @brief Создаёт подсветку без словаря и без строк определения.
 *
 * Память разбора берётся сразу — под самую длинную строку и
 * @c RESERVED_NAMES имён, — чтобы на клавишу её не брать.
 */
moka::shell::line_highlighter::line_highlighter()
    : _highlighter{}
    , _theme{}
    , _base_style{}
    , _base_style_length{0}
    , _text{}
    , _lines_size{0}
    , _text_size{0}
    , _is_full{false}
    , _is_scanned{false}
{
    _highlighter.reserve(moka::vt::MAX_LINE_BYTES, RESERVED_NAMES);
}

/**
 * @brief Задаёт словарь Форта.
 * @param dictionary Словарь; должен жить, пока подсветка им пользуется;
 *        @c nullptr — подсветки нет.
 */
void moka::shell::line_highlighter::set_dictionary(moka::editor::dictionary *dictionary)
{
    _highlighter.set_dictionary(dictionary);
    _is_scanned = false;
}

/**
 * @brief Начинает новую строку: задаёт вид ролей и вид текста строки.
 *
 * Строка, выполненная перед этой, могла определить слова, поэтому строка
 * разбирается заново.
 *
 * @param theme Вид ролей — по числу цветов видеорежима; копируется, а его
 *        строки должны жить, пока живёт подсветка.
 * @param base_style Вид текста, с которым начинается строка, — последовательность
 *        @c SGR (moka::vt::style::sgr()); копируется.
 */
void moka::shell::line_highlighter::start(const moka::editor::theme &theme,
                                          std::string_view base_style)
{
    _theme = theme;
    _base_style_length = std::min(base_style.size(), _base_style.size());
    std::copy_n(base_style.data(), _base_style_length, _base_style.data());
    _is_scanned = false;
}

/**
 * @brief Добавляет строку незаконченного определения или комментария.
 *
 * Следующие строки разбираются вместе с ней. Если строки определения не
 * помещаются в @c MAX_LINES_BYTES, эта и следующие не хранятся: подсветка
 * может не узнать комментарий или область, открытые в них.
 *
 * @param line Выполненная строка, после которой ff ждёт продолжения.
 */
void moka::shell::line_highlighter::add_line(std::string_view line)
{
    if (_is_full || _lines_size + line.size() + 1 > MAX_LINES_BYTES)
    {
        _is_full = true;
        return;
    }
    std::copy_n(line.data(), line.size(), _text.data() + _lines_size);
    _lines_size += line.size();
    _text[_lines_size++] = '\n';
    _text_size = _lines_size;
    _text[_text_size] = '\0';
    _is_scanned = false;
}

/**
 * @brief Забывает строки незаконченного определения: ff ждёт новую строку вне определения
 *        и комментария.
 */
void moka::shell::line_highlighter::clear_lines()
{
    _lines_size = 0;
    _text_size = 0;
    _text[0] = '\0';
    _is_full = false;
    _is_scanned = false;
}

/**
 * @brief Находит вид каждого байта строки (moka::vt::highlight_source).
 *
 * Строка разбирается вместе со строками незаконченного определения, и
 * только если она изменилась. Неизвестное слово у курсора — в котором он
 * стоит или сразу за которым — пока без подсветки.
 *
 * @param line Строка UTF-8, не длиннее @c moka::vt::MAX_LINE_BYTES.
 * @param cursor Курсор в строке, байты; @c NO_CURSOR — строка набрана.
 * @param styles Куда записать номер вида каждого байта; размер — как у строки.
 */
void moka::shell::line_highlighter::highlight(std::string_view line, std::size_t cursor,
                                              std::span<std::uint8_t> styles)
{
    assert(line.size() <= static_cast<std::size_t>(moka::vt::MAX_LINE_BYTES));
    assert(styles.size() == line.size());
    const std::string_view scanned{_text.data() + _lines_size, _text_size - _lines_size};
    if (!_is_scanned || scanned != line)
    {
        std::copy_n(line.data(), line.size(), _text.data() + _lines_size);
        _text_size = _lines_size + line.size();
        _text[_text_size] = '\0';
        _highlighter.scan(_text.data(), _lines_size, _text_size);
        _is_scanned = true;
    }

    // Слово у курсора — от пробела слева до пробела справа, если курсор
    // не в его начале: в начале слова его ещё не правят.
    std::size_t typed_start = cursor;
    std::size_t typed_end = cursor;
    if (cursor <= line.size())
    {
        while (typed_start > 0 && line[typed_start - 1] != ' ')
            --typed_start;
        if (typed_start < cursor)
        {
            while (typed_end < line.size() && line[typed_end] != ' ')
                ++typed_end;
        }
    }

    for (std::size_t i = 0; i < line.size(); ++i)
    {
        moka::editor::highlighter::role role = _highlighter.role_at(_lines_size + i);
        if (role == moka::editor::highlighter::role::unknown && typed_start <= i && i < typed_end)
            role = moka::editor::highlighter::role::plain;
        styles[i] = _theme.style(role).empty() ? 0 : static_cast<std::uint8_t>(role);
    }
}

/**
 * @brief Возвращает последовательность @c SGR вида (moka::vt::highlight_source).
 * @param number Номер вида: 0 — вид текста строки (start()), другие — номер роли подсветки.
 * @return Последовательность; живёт до следующего start().
 */
std::string_view moka::shell::line_highlighter::style(std::uint8_t number) const
{
    if (number == 0)
        return std::string_view{_base_style.data(), _base_style_length};
    return _theme.style(static_cast<moka::editor::highlighter::role>(number));
}
