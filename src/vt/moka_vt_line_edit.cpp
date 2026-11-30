/**
 * @file moka_vt_line_edit.h
 * @brief Объявление редактора строки moka::vt::line_edit.
 */

/**
 * @file moka_vt_line_edit.cpp
 * @brief Редактор строки в духе readline: клавиши Emacs, история, поиск, дополнение по Tab.
 */

#include "moka_vt_line_edit.h"

#include "moka_vt_controls.h"
#include "moka_vt_utf8.h"

#include <algorithm>
#include <cassert>
#include <charconv>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <vector>


/**
 * @class moka::vt::line_edit
 * @brief Редактор строки в духе readline (раздел 7.4 документа об устройстве).
 *
 * Редактор получает события клавиатуры (feed()) и всё, что видно, выводит
 * байтами в поток вывода — приглашение, эхо, перерисовку, движение
 * курсора, — поэтому одинаково работает на мониторе и в терминале ПК.
 * Клавиши — как в Emacs и bash: движение по знакам и словам, удаление,
 * вставка удалённого (Ctrl+Y), история (↑, ↓, Ctrl+P, Ctrl+N), поиск по
 * ней (Ctrl+R) и дополнение слова по Tab в стиле bash. Слово — знаки между
 * пробелами, как у Форта.
 *
 * Строка хранится в UTF-8, курсор и удаление идут по целым знакам. Длинная
 * строка переносится на следующие строки экрана. Переносит её сам
 * редактор — CR LF после последнего столбца, а не перенос терминала, —
 * поэтому и в окне терминала ПК шире экрана строка выглядит так же.
 * Приглашение начинается там, где стоит курсор: обычно в начале строки
 * экрана, а вызывающий может начать его и дальше в строке — после своего
 * текста (start()).
 *
 * Строки в историю добавляет вызывающий: так он может и записать их в файл.
 * Вывод копится в буфере и уходит к получателю в конце обработки клавиши.
 *
 * Подсветку синтаксиса даёт источник (set_highlight_source()): вид каждого
 * байта строки. Правка его не спрашивает — новые знаки выводятся видом
 * знака перед ними, — а вызывающий зовёт highlight(), когда клавиши
 * перестали приходить: тогда выводятся заново только знаки, вид которых
 * изменился, и текст, вставленный в терминал ПК, идёт без задержки.
 * Строку, выведенную заново целиком, — из истории, после Ctrl+L, при
 * поиске — редактор подсвечивает сразу.
 */


namespace moka::vt::p
{

/** @brief Начало приглашения поиска по истории, как в bash. */
constexpr std::string_view SEARCH_PROMPT = "(reverse-i-search)`";

/** @brief Начало приглашения поиска, когда строка не нашлась. */
constexpr std::string_view FAILED_SEARCH_PROMPT = "(failed reverse-i-search)`";

/** @brief Конец приглашения поиска. */
constexpr std::string_view SEARCH_PROMPT_END = "': ";

/** @brief Промежуток между столбцами списка вариантов дополнения, знакоместа. */
constexpr int COMPLETION_GAP = 2;

/**
 * @brief Возвращает значение события Ctrl+буква — управляющий знак 1–26.
 * @param letter Заглавная латинская буква.
 * @return Значение для сравнения с moka::vt::key_event::value().
 */
constexpr std::uint32_t ctrl_key(char letter)
{
    return static_cast<std::uint32_t>(letter - 'A' + 1);
}

/**
 * @brief Возвращает значение события знака с Alt.
 * @param code_point Код знака.
 * @return Значение для сравнения с moka::vt::key_event::value().
 */
constexpr std::uint32_t alt_key(std::uint32_t code_point)
{
    return moka::vt::key_event{code_point, moka::vt::key_event::ALT}.value();
}

/**
 * @brief Возвращает значение события особой клавиши.
 * @param key Особая клавиша.
 * @param modifiers Признаки moka::vt::key_event.
 * @return Значение для сравнения с moka::vt::key_event::value().
 */
constexpr std::uint32_t special_key_value(moka::vt::special_key key, std::uint32_t modifiers = 0)
{
    return moka::vt::key_event{key, modifiers}.value();
}

/**
 * @brief Переводит заглавную латинскую букву в строчную; остальное не меняет.
 * @param byte Байт текста.
 * @return Байт без учёта регистра латиницы.
 */
constexpr char fold_latin_case(char byte)
{
    return byte >= 'A' && byte <= 'Z' ? static_cast<char>(byte - 'A' + 'a') : byte;
}

/**
 * @brief Считает общее начало двух слов без учёта регистра латиницы.
 *
 * Общее начало не режет знак UTF-8 слова @p a пополам.
 *
 * @param a Первое слово.
 * @param b Второе слово.
 * @return Длина общего начала, байты.
 */
std::size_t common_prefix_length(std::string_view a, std::string_view b)
{
    const std::size_t size = std::min(a.size(), b.size());
    std::size_t length = 0;
    while (length < size
           && moka::vt::p::fold_latin_case(a[length]) == moka::vt::p::fold_latin_case(b[length]))
        ++length;
    while (length > 0 && length < a.size() && (static_cast<std::uint8_t>(a[length]) & 0xC0) == 0x80)
        --length;
    return length;
}

/**
 * @brief Сравнивает слова для списка вариантов: по алфавиту без учёта регистра латиницы.
 * @param a Первое слово.
 * @param b Второе слово.
 * @return @c true, если @p a идёт раньше @p b.
 */
bool is_word_before(std::string_view a, std::string_view b)
{
    const std::size_t size = std::min(a.size(), b.size());
    for (std::size_t i = 0; i < size; ++i)
    {
        const std::uint8_t x = static_cast<std::uint8_t>(moka::vt::p::fold_latin_case(a[i]));
        const std::uint8_t y = static_cast<std::uint8_t>(moka::vt::p::fold_latin_case(b[i]));
        if (x != y)
            return x < y;
    }
    return a.size() < b.size();
}

}


// Открытые

/**
 * @brief Создаёт редактор; строку начинает start().
 * @param output Куда выводить; должен жить дольше редактора.
 * @param history История строк для ↑, ↓ и Ctrl+R; должна жить дольше редактора.
 */
moka::vt::line_edit::line_edit(moka::vt::writer &output, const moka::vt::line_history &history)
    : _output{output}
    , _history{history}
    , _word_source{nullptr}
    , _highlight_source{nullptr}
    , _prompt{}
    , _columns{1}
    , _origin{0}
    , _text_start{0}
    , _line{}
    , _length{0}
    , _cursor{0}
    , _draft{}
    , _draft_length{0}
    , _kill{}
    , _kill_length{0}
    , _query{}
    , _query_length{0}
    , _search_prompt{}
    , _search_prompt_length{0}
    , _history_age{-1}
    , _search_age{-1}
    , _is_searching{false}
    , _is_search_failed{false}
    , _was_tab{false}
    , _styles{}
    , _is_styled{false}
    , _drawn_cursor{0}
    , _out{}
    , _out_length{0}
{
}

/**
 * @brief Задаёт источник слов для дополнения по Tab.
 *
 * Слова редактор спрашивает у источника при каждом нажатии Tab и не
 * хранит, поэтому дополняет и только что определённые слова.
 *
 * @param source Источник; должен жить, пока редактор им пользуется;
 *        @c nullptr — дополнять нечем, Tab отвечает звонком.
 */
void moka::vt::line_edit::set_word_source(moka::vt::word_source *source)
{
    _word_source = source;
}

/**
 * @brief Задаёт источник подсветки синтаксиса.
 *
 * Вид знаков редактор спрашивает у источника, когда выводит строку заново
 * целиком, в highlight() и когда строку набрали (Enter).
 *
 * @param source Источник; должен жить, пока редактор им пользуется;
 *        @c nullptr — строка без подсветки. Задаётся до start().
 */
void moka::vt::line_edit::set_highlight_source(moka::vt::highlight_source *source)
{
    _highlight_source = source;
}

/**
 * @brief Начинает новую строку: выводит приглашение.
 *
 * Курсор должен стоять в столбце @p column и не ждать переноса: в начале
 * строки экрана или после текста, который вывел вызывающий, — например,
 * вопроса перед ответом.
 *
 * @param prompt Приглашение; может содержать последовательности CSI —
 *        например, цвет — и должно жить, пока набирается строка.
 * @param columns Ширина экрана в знакоместах (moka::vt::terminal::columns()).
 * @param column Столбец курсора, с которого начинается приглашение.
 */
void moka::vt::line_edit::start(std::string_view prompt, int columns, int column)
{
    assert(columns > 0);
    _prompt = prompt;
    _columns = columns;
    _origin = std::clamp(column, 0, columns - 1);
    _length = 0;
    _cursor = 0;
    _history_age = -1;
    _is_searching = false;
    _was_tab = false;
    _drawn_cursor = _origin;
    redraw();
    flush();
}

/**
 * @brief Обрабатывает событие клавиатуры.
 * @param key Событие от moka::vt::input_parser.
 * @return @c moka::vt::line_edit::result::accepted — строка готова (line()),
 *         @c moka::vt::line_edit::result::cancelled — отменена,
 *         @c moka::vt::line_edit::result::editing — набирается дальше.
 */
moka::vt::line_edit::result moka::vt::line_edit::feed(moka::vt::key_event key)
{
    const bool was_tab = _was_tab;
    _was_tab = false;
    const moka::vt::line_edit::result result =
        _is_searching ? edit_search(key) : edit(key, was_tab);
    flush();
    return result;
}

/**
 * @brief Обновляет подсветку: выводит заново знаки строки, вид которых изменился.
 *
 * Правка строки подсветку не обновляет, и вид знаков после неё может быть
 * прежним; вызывающий зовёт highlight(), когда клавиши перестали
 * приходить. Слово у курсора источник подсветки считает ещё не набранным.
 * Без источника (set_highlight_source()) ничего не делает.
 */
void moka::vt::line_edit::highlight()
{
    restyle(shown_cursor());
    flush();
}


// Закрытые

/**
 * @brief Обрабатывает клавишу правки строки.
 * @param key Событие клавиатуры.
 * @param was_tab Был ли предыдущей клавишей Tab.
 * @return Чем кончилась обработка.
 */
moka::vt::line_edit::result moka::vt::line_edit::edit(moka::vt::key_event key, bool was_tab)
{
    const std::string_view text = line();
    switch (key.value())
    {
        case moka::vt::CR:
        case moka::vt::LF:
            return accept();

        case moka::vt::p::ctrl_key('C'):
            return cancel();

        case moka::vt::p::special_key_value(moka::vt::special_key::left):
        case moka::vt::p::ctrl_key('B'):
            move_to(moka::vt::utf8::previous(text, _cursor));
            break;

        case moka::vt::p::special_key_value(moka::vt::special_key::right):
        case moka::vt::p::ctrl_key('F'):
            move_to(moka::vt::utf8::next(text, _cursor));
            break;

        case moka::vt::p::special_key_value(moka::vt::special_key::left, moka::vt::key_event::CTRL):
        case moka::vt::p::alt_key('b'):
        case moka::vt::p::alt_key('B'):
            move_to(word_left(_cursor));
            break;

        case moka::vt::p::special_key_value(moka::vt::special_key::right,
                                            moka::vt::key_event::CTRL):
        case moka::vt::p::alt_key('f'):
        case moka::vt::p::alt_key('F'):
            move_to(word_right(_cursor));
            break;

        case moka::vt::p::special_key_value(moka::vt::special_key::home):
        case moka::vt::p::ctrl_key('A'):
            move_to(0);
            break;

        case moka::vt::p::special_key_value(moka::vt::special_key::end):
        case moka::vt::p::ctrl_key('E'):
            move_to(_length);
            break;

        case moka::vt::DEL:
        case moka::vt::BS:
            if (_cursor > 0)
                replace(moka::vt::utf8::previous(text, _cursor), _cursor, {});
            break;

        case moka::vt::p::special_key_value(moka::vt::special_key::del):
        case moka::vt::p::ctrl_key('D'):
            if (_cursor < _length)
                replace(_cursor, moka::vt::utf8::next(text, _cursor), {});
            break;

        case moka::vt::p::ctrl_key('W'):
        case moka::vt::p::alt_key(moka::vt::DEL):
            kill(word_left(_cursor), _cursor);
            break;

        case moka::vt::p::alt_key('d'):
        case moka::vt::p::alt_key('D'):
            kill(_cursor, word_right(_cursor));
            break;

        case moka::vt::p::ctrl_key('K'):
            kill(_cursor, _length);
            break;

        case moka::vt::p::ctrl_key('U'):
            kill(0, _cursor);
            break;

        case moka::vt::p::ctrl_key('Y'):
            replace(_cursor, _cursor, std::string_view{_kill.data(), _kill_length});
            break;

        case moka::vt::p::special_key_value(moka::vt::special_key::up):
        case moka::vt::p::ctrl_key('P'):
            recall(_history_age + 1);
            break;

        case moka::vt::p::special_key_value(moka::vt::special_key::down):
        case moka::vt::p::ctrl_key('N'):
            recall(_history_age - 1);
            break;

        case moka::vt::p::ctrl_key('R'):
            start_search();
            break;

        case moka::vt::HT:
            _was_tab = !complete(was_tab);
            break;

        case moka::vt::p::ctrl_key('L'):
            write("\x1b[H\x1b[2J");
            // Текста перед приглашением на чистом экране больше нет.
            _origin = 0;
            _drawn_cursor = 0;
            redraw();
            break;

        default:
            if (!key.is_special() && key.modifiers() == 0
                && moka::vt::utf8::is_printable(key.code()))
            {
                std::array<char, moka::vt::utf8::MAX_BYTES> bytes{};
                const int count = moka::vt::utf8::encode(key.code(), bytes);
                replace(_cursor, _cursor,
                        std::string_view{bytes.data(), static_cast<std::size_t>(count)});
            }
            break;
    }
    return moka::vt::line_edit::result::editing;
}

/**
 * @brief Обрабатывает клавишу во время поиска по истории.
 *
 * Знак дописывается в строку поиска, Ctrl+R ищет строку старше, Backspace
 * стирает последний знак поиска, Enter выполняет найденную строку, Ctrl+G
 * и Esc возвращают строку, какой она была до поиска, Ctrl+C отменяет её.
 * Любая другая клавиша кончает поиск с найденной строкой и правит её.
 *
 * @param key Событие клавиатуры.
 * @return Чем кончилась обработка.
 */
moka::vt::line_edit::result moka::vt::line_edit::edit_search(moka::vt::key_event key)
{
    switch (key.value())
    {
        case moka::vt::p::ctrl_key('R'):
            if (_query_length > 0)
                search(_search_age + 1);
            else
                bell();
            return moka::vt::line_edit::result::editing;

        case moka::vt::DEL:
        case moka::vt::BS:
            if (_query_length > 0)
            {
                _query_length = moka::vt::utf8::previous(query(), _query_length);
                if (_query_length > 0)
                    search(0);
                else
                {
                    _search_age = -1;
                    _is_search_failed = false;
                    update_search_prompt();
                    redraw();
                }
            }
            return moka::vt::line_edit::result::editing;

        case moka::vt::p::ctrl_key('G'):
        case moka::vt::ESC:
            stop_search(false);
            return moka::vt::line_edit::result::editing;

        case moka::vt::p::ctrl_key('C'):
            stop_search(false);
            return cancel();

        case moka::vt::CR:
        case moka::vt::LF:
            stop_search(true);
            return accept();

        default:
            break;
    }

    if (!key.is_special() && key.modifiers() == 0 && moka::vt::utf8::is_printable(key.code()))
    {
        std::array<char, moka::vt::utf8::MAX_BYTES> bytes{};
        const std::size_t count =
            static_cast<std::size_t>(moka::vt::utf8::encode(key.code(), bytes));
        if (_query_length + count > _query.size())
        {
            bell();
            return moka::vt::line_edit::result::editing;
        }
        std::copy_n(bytes.data(), count, _query.data() + _query_length);
        _query_length += count;
        search(std::max(_search_age, 0));
        return moka::vt::line_edit::result::editing;
    }

    stop_search(true);
    return edit(key, false);
}

/**
 * @brief Заканчивает строку: курсор уходит в начало строки экрана под ней.
 *
 * Слово у курсора больше не набирают, и подсветка показывает его, как
 * остальные. Если строку правили после highlight() — например, её
 * вставили в терминал ПК, — подсветка не обновляется: вставленный текст
 * идёт без задержки.
 *
 * @return @c moka::vt::line_edit::result::accepted.
 */
moka::vt::line_edit::result moka::vt::line_edit::accept()
{
    if (_is_styled)
        restyle(moka::vt::highlight_source::NO_CURSOR);
    move_cursor(position(line(), _length));
    // Если строка кончилась ровно на краю экрана, курсор уже на новой строке.
    if (_drawn_cursor % _columns != 0 || _drawn_cursor == 0)
        write("\r\n");
    return moka::vt::line_edit::result::accepted;
}

/**
 * @brief Отменяет строку: за ней выводится @c ^C, курсор уходит на новую строку экрана.
 *
 * Отменённый текст остаётся на экране, как в bash, а line() возвращает пустую строку.
 *
 * @return @c moka::vt::line_edit::result::cancelled.
 */
moka::vt::line_edit::result moka::vt::line_edit::cancel()
{
    move_cursor(position(line(), _length));
    put("^C");
    if (_drawn_cursor % _columns != 0)
        write("\r\n");
    _length = 0;
    _cursor = 0;
    return moka::vt::line_edit::result::cancelled;
}

/**
 * @brief Заменяет часть строки текстом и ставит курсор за ним.
 *
 * Если строка стала бы длиннее @c moka::vt::MAX_LINE_BYTES, ничего не
 * меняется и звучит звонок.
 *
 * @param from Начало заменяемой части, байты.
 * @param to Её конец.
 * @param text Новый текст, не из самой строки; пустой — часть удаляется.
 */
void moka::vt::line_edit::replace(std::size_t from, std::size_t to, std::string_view text)
{
    if (from == to && text.empty())
        return;
    if (_length - (to - from) + text.size() > _line.size())
    {
        bell();
        return;
    }
    char *const data = _line.data();
    std::memmove(data + from + text.size(), data + to, _length - to);
    std::copy_n(text.data(), text.size(), data + from);
    // Вид сдвигается вместе со знаками. Новые знаки до highlight() — вида
    // знака перед ними: набранное подряд обычно продолжает тот же кусок.
    std::uint8_t *const styles = _styles.data();
    std::memmove(styles + from + text.size(), styles + to, _length - to);
    std::fill_n(styles + from, text.size(), from > 0 ? styles[from - 1] : std::uint8_t{0});
    _is_styled = false;
    _length = _length - (to - from) + text.size();
    _cursor = from + text.size();
    redraw_from(from);
}

/**
 * @brief Удаляет часть строки и запоминает её для Ctrl+Y.
 * @param from Начало части, байты.
 * @param to Её конец.
 */
void moka::vt::line_edit::kill(std::size_t from, std::size_t to)
{
    if (from == to)
        return;
    _kill_length = to - from;
    std::copy_n(_line.data() + from, _kill_length, _kill.data());
    replace(from, to, {});
}

/**
 * @brief Ставит курсор в строке.
 * @param index Начало знака или конец строки, байты.
 */
void moka::vt::line_edit::move_to(std::size_t index)
{
    _cursor = index;
    move_cursor(position(line(), index));
}

/**
 * @brief Находит начало слова слева: пробелы пропускаются, затем знаки слова.
 * @param index Откуда искать, байты.
 * @return Начало слова.
 */
std::size_t moka::vt::line_edit::word_left(std::size_t index) const
{
    while (index > 0 && _line[index - 1] == ' ')
        --index;
    return word_start(index);
}

/**
 * @brief Находит конец слова справа: пробелы пропускаются, затем знаки слова.
 * @param index Откуда искать, байты.
 * @return Конец слова.
 */
std::size_t moka::vt::line_edit::word_right(std::size_t index) const
{
    while (index < _length && _line[index] == ' ')
        ++index;
    while (index < _length && _line[index] != ' ')
        ++index;
    return index;
}

/**
 * @brief Находит начало слова, в котором стоит место: знаки слева до пробела.
 * @param index Место в строке, байты.
 * @return Начало слова; если слева пробел — само место.
 */
std::size_t moka::vt::line_edit::word_start(std::size_t index) const
{
    while (index > 0 && _line[index - 1] != ' ')
        --index;
    return index;
}

/**
 * @brief Заменяет всю строку и выводит её заново.
 * @param text Новая строка, не из самой строки.
 * @param cursor Курсор в новой строке, байты.
 */
void moka::vt::line_edit::set_line(std::string_view text, std::size_t cursor)
{
    _length = std::min(text.size(), _line.size());
    std::copy_n(text.data(), _length, _line.data());
    _cursor = std::min(cursor, _length);
    find_styles(_cursor);
    redraw_from(0);
}

/**
 * @brief Запоминает набираемую строку, если показ уходит в историю впервые.
 */
void moka::vt::line_edit::save_draft()
{
    if (_history_age >= 0)
        return;
    std::copy_n(_line.data(), _length, _draft.data());
    _draft_length = _length;
}

/**
 * @brief Показывает строку истории вместо набираемой.
 *
 * Набираемая строка запоминается при первом шаге в историю, и ↓ после
 * самой новой строки истории возвращает её. Правка показанной строки
 * истории при следующем шаге пропадает: в истории строка остаётся, какой
 * была. Шаг за пределы истории подаёт звонок.
 *
 * @param age Номер строки истории; @c -1 — набираемая строка.
 */
void moka::vt::line_edit::recall(int age)
{
    if (age < -1 || age >= _history.size())
    {
        bell();
        return;
    }
    save_draft();
    _history_age = age;
    const std::string_view text =
        age < 0 ? std::string_view{_draft.data(), _draft_length} : _history.line(age);
    set_line(text, text.size());
}

/**
 * @brief Дополняет слово перед курсором словами источника, как bash.
 *
 * Варианты — слова источника (set_word_source()), которые начинаются с
 * набранной части слова, без учёта регистра латиницы. Единственный
 * вариант заменяет набранное целиком, и за ним ставится пробел; у
 * нескольких набранное дополняется до общего начала. Если дополнять
 * нечего, звучит звонок; следующий Tab сразу за таким выводит список
 * вариантов — как в readline.
 *
 * @param was_tab Был ли предыдущей клавишей Tab, который строку не изменил.
 * @return @c true, если строка изменилась.
 */
bool moka::vt::line_edit::complete(bool was_tab)
{
    const std::size_t start = word_start(_cursor);
    const std::string_view prefix = line().substr(start, _cursor - start);

    std::vector<std::string_view> matches;
    if (_word_source)
    {
        _word_source->for_each_word(
            [&matches, prefix](std::string_view word)
            {
                if (moka::vt::p::common_prefix_length(word, prefix) == prefix.size())
                    matches.push_back(word);
            });
    }
    if (matches.empty())
    {
        bell();
        return false;
    }

    if (matches.size() == 1)
    {
        replace(start, _cursor, matches[0]);
        if (_cursor == _length || _line[_cursor] != ' ')
            replace(_cursor, _cursor, " ");
        return true;
    }

    std::size_t common = matches[0].size();
    for (const std::string_view word : matches)
        common = std::min(common, moka::vt::p::common_prefix_length(matches[0], word));
    if (common > prefix.size())
    {
        replace(start, _cursor, matches[0].substr(0, common));
        return true;
    }
    if (was_tab)
        list(matches);
    else
        bell();
    return false;
}

/**
 * @brief Выводит варианты дополнения столбцами под строкой и выводит строку заново.
 * @param matches Варианты; сортируются по алфавиту без учёта регистра латиницы.
 */
void moka::vt::line_edit::list(std::span<std::string_view> matches)
{
    std::sort(matches.begin(), matches.end(), moka::vt::p::is_word_before);
    int width = 0;
    for (const std::string_view word : matches)
        width = std::max(width, moka::vt::utf8::length(word));
    width += moka::vt::p::COMPLETION_GAP;
    const std::size_t per_row = static_cast<std::size_t>(std::max(1, _columns / width));

    move_cursor(position(line(), _length));
    if (_drawn_cursor % _columns != 0 || _drawn_cursor == 0)
        write("\r\n");
    for (std::size_t i = 0; i < matches.size(); ++i)
    {
        write(matches[i]);
        if ((i + 1) % per_row == 0 || i + 1 == matches.size())
            write("\r\n");
        else
        {
            for (int column = moka::vt::utf8::length(matches[i]); column < width; ++column)
                write(" ");
        }
    }
    _origin = 0;
    _drawn_cursor = 0;
    redraw();
}

/**
 * @brief Начинает поиск по истории (Ctrl+R).
 */
void moka::vt::line_edit::start_search()
{
    save_draft();
    _is_searching = true;
    _is_search_failed = false;
    _query_length = 0;
    _search_age = -1;
    update_search_prompt();
    redraw();
}

/**
 * @brief Ищет строку истории со строкой поиска и показывает её.
 *
 * Если строки нет, остаётся прежняя найденная, приглашение сообщает о
 * неудаче и звучит звонок.
 *
 * @param age С какой строки истории искать — к более старым.
 */
void moka::vt::line_edit::search(int age)
{
    const int found = _history.find(query(), age);
    if (found >= 0)
    {
        _search_age = found;
        _is_search_failed = false;
    }
    else
    {
        _is_search_failed = true;
        bell();
    }
    update_search_prompt();
    redraw();
}

/**
 * @brief Кончает поиск по истории.
 * @param is_kept @c true — найденная строка становится набираемой, курсор
 *        — на найденном тексте; @c false — строка остаётся, какой была до поиска.
 */
void moka::vt::line_edit::stop_search(bool is_kept)
{
    if (is_kept && _search_age >= 0)
    {
        const std::size_t cursor = shown_cursor();
        const std::string_view match = _history.line(_search_age);
        _length = std::min(match.size(), _line.size());
        std::copy_n(match.data(), _length, _line.data());
        _cursor = std::min(cursor, _length);
        _history_age = _search_age;
    }
    _is_searching = false;
    redraw();
}

/**
 * @brief Собирает приглашение поиска из строки поиска.
 */
void moka::vt::line_edit::update_search_prompt()
{
    std::size_t length = 0;
    for (const std::string_view part :
         {_is_search_failed ? moka::vt::p::FAILED_SEARCH_PROMPT : moka::vt::p::SEARCH_PROMPT,
          query(), moka::vt::p::SEARCH_PROMPT_END})
    {
        std::copy_n(part.data(), part.size(), _search_prompt.data() + length);
        length += part.size();
    }
    _search_prompt_length = length;
}

/**
 * @brief Возвращает строку поиска.
 * @return Строка UTF-8.
 */
std::string_view moka::vt::line_edit::query() const
{
    return std::string_view{_query.data(), _query_length};
}

/**
 * @brief Возвращает показанное приглашение: обычное или приглашение поиска.
 * @return Приглашение.
 */
std::string_view moka::vt::line_edit::shown_prompt() const
{
    return _is_searching ? std::string_view{_search_prompt.data(), _search_prompt_length} : _prompt;
}

/**
 * @brief Возвращает показанный текст: набираемую строку или найденную строку истории.
 * @return Текст UTF-8.
 */
std::string_view moka::vt::line_edit::shown_text() const
{
    return _is_searching && _search_age >= 0 ? _history.line(_search_age) : line();
}

/**
 * @brief Возвращает курсор в показанном тексте: при поиске — на найденном тексте.
 * @return Место в тексте, байты.
 */
std::size_t moka::vt::line_edit::shown_cursor() const
{
    if (!_is_searching || _search_age < 0)
        return _cursor;
    const std::string_view match = _history.line(_search_age);
    const std::size_t index = match.find(query());
    return index == std::string_view::npos ? match.size() : index;
}

/**
 * @brief Находит вид знаков показанного текста, который выводится заново целиком.
 * @param cursor Курсор для источника подсветки.
 */
void moka::vt::line_edit::find_styles(std::size_t cursor)
{
    if (!_highlight_source)
        return;
    const std::string_view text = shown_text();
    assert(text.size() <= _styles.size());
    _highlight_source->highlight(text, cursor, std::span{_styles.data(), text.size()});
    _is_styled = true;
}

/**
 * @brief Находит вид знаков показанного текста и выводит заново знаки, вид которых изменился.
 *
 * Текст на экране тот же, меняется только вид; курсор возвращается на место.
 *
 * @param cursor Курсор для источника подсветки;
 *        @c moka::vt::highlight_source::NO_CURSOR — строка набрана.
 */
void moka::vt::line_edit::restyle(std::size_t cursor)
{
    if (!_highlight_source)
        return;
    const std::string_view text = shown_text();
    assert(text.size() <= _styles.size());
    std::array<std::uint8_t, moka::vt::MAX_LINE_BYTES> styles{};
    _highlight_source->highlight(text, cursor, std::span{styles.data(), text.size()});
    _is_styled = true;

    // Выводится заново всё от первого байта, вид которого изменился, до последнего.
    std::size_t from = text.size();
    std::size_t to = 0;
    for (std::size_t i = 0; i < text.size(); ++i)
    {
        if (styles[i] != _styles[i])
        {
            from = std::min(from, i);
            to = i + 1;
        }
    }
    std::copy_n(styles.data(), text.size(), _styles.data());
    if (from >= to)
        return;
    // Целыми знаками: с начала знака, в котором первый такой байт.
    from = moka::vt::utf8::previous(text, from + 1);
    move_cursor(position(text, from));
    put_styled(text, from, to);
    move_cursor(position(text, shown_cursor()));
}

/**
 * @brief Выводит заново приглашение и текст, начиная с места приглашения.
 *
 * Вид знаков находится заново. Остаток прежнего вывода стирается до конца
 * экрана.
 */
void moka::vt::line_edit::redraw()
{
    move_cursor(_origin);
    put(shown_prompt());
    _text_start = _drawn_cursor;
    const std::string_view text = shown_text();
    find_styles(shown_cursor());
    put_styled(text, 0, text.size());
    write("\x1b[J");
    move_cursor(position(text, shown_cursor()));
}

/**
 * @brief Выводит заново строку с заданного места до конца.
 *
 * Знаки выводятся с видом, который у них уже есть (@c _styles). Остаток
 * прежнего вывода стирается до конца экрана, затем курсор встаёт на место.
 *
 * @param index С какого места строки, байты.
 */
void moka::vt::line_edit::redraw_from(std::size_t index)
{
    const std::string_view text = line();
    move_cursor(position(text, index));
    put_styled(text, index, text.size());
    write("\x1b[J");
    move_cursor(position(text, _cursor));
}

/**
 * @brief Возвращает знакоместо места в тексте, считая от начала первой строки экрана.
 * @param text Показанный текст.
 * @param index Место в тексте, байты.
 * @return Номер знакоместа.
 */
int moka::vt::line_edit::position(std::string_view text, std::size_t index) const
{
    return _text_start + moka::vt::utf8::length(text.substr(0, index));
}

/**
 * @brief Передвигает курсор экрана последовательностями CUU, CUD, CUF, CUB.
 * @param target Знакоместо, считая от начала первой строки экрана; его строка уже выведена.
 */
void moka::vt::line_edit::move_cursor(int target)
{
    const int row = _drawn_cursor / _columns;
    const int target_row = target / _columns;
    if (target_row < row)
        write_csi(row - target_row, 'A');
    else if (target_row > row)
        write_csi(target_row - row, 'B');

    const int column = _drawn_cursor % _columns;
    const int target_column = target % _columns;
    if (target_column == 0 && column != 0)
        write("\r");
    else if (target_column < column)
        write_csi(column - target_column, 'D');
    else if (target_column > column)
        write_csi(target_column - column, 'C');
    _drawn_cursor = target;
}

/**
 * @brief Выводит текст с места курсора и переносит его на следующую строку экрана.
 *
 * После последнего столбца выводится CR LF. Последовательности CSI —
 * например, цвет в приглашении — места не занимают.
 *
 * @param text Текст UTF-8.
 */
void moka::vt::line_edit::put(std::string_view text)
{
    std::size_t index = 0;
    while (index < text.size())
    {
        const std::uint8_t byte = static_cast<std::uint8_t>(text[index]);
        if (byte == moka::vt::ESC)
        {
            std::size_t end = index + 1;
            if (end < text.size() && text[end] == '[')
            {
                ++end;
                while (end < text.size() && (text[end] < 0x40 || text[end] > 0x7E))
                    ++end;
            }
            end = std::min(end + 1, text.size());
            write(text.substr(index, end - index));
            index = end;
            continue;
        }

        const std::size_t next = moka::vt::utf8::next(text, index);
        write(text.substr(index, next - index));
        index = next;
        if (byte < 0x20)
            continue;
        ++_drawn_cursor;
        if (_drawn_cursor % _columns == 0)
            write("\r\n");
    }
}

/**
 * @brief Выводит часть показанного текста с её видом (@c _styles) и после неё возвращает
 *        вид текста строки.
 *
 * Перед частью на экране — вид текста строки, вид 0. Без источника
 * подсветки — то же, что put().
 *
 * @param text Показанный текст.
 * @param from Начало части, байты: начало знака.
 * @param to Её конец; знак, в котором он, выводится целиком.
 */
void moka::vt::line_edit::put_styled(std::string_view text, std::size_t from, std::size_t to)
{
    if (!_highlight_source)
    {
        put(text.substr(from, to - from));
        return;
    }
    std::uint8_t shown = 0;
    std::size_t index = from;
    while (index < to)
    {
        const std::size_t next = moka::vt::utf8::next(text, index);
        const std::uint8_t style = _styles[index];
        if (style != shown)
        {
            // Вид знака — поверх вида текста строки, поэтому прежний
            // сначала сбрасывается: полужирный не должен остаться под
            // подчёркнутым.
            if (shown != 0)
                write(_highlight_source->style(0));
            if (style != 0)
                write(_highlight_source->style(style));
            shown = style;
        }
        put(text.substr(index, next - index));
        index = next;
    }
    if (shown != 0)
        write(_highlight_source->style(0));
}

/**
 * @brief Выводит последовательность CSI с числом: <tt>ESC [число буква</tt>.
 * @param count Число.
 * @param final_byte Последний байт.
 */
void moka::vt::line_edit::write_csi(int count, char final_byte)
{
    std::array<char, 16> bytes{'\x1b', '['};
    const std::to_chars_result result =
        std::to_chars(bytes.data() + 2, bytes.data() + bytes.size() - 1, count);
    *result.ptr = final_byte;
    write(std::string_view{bytes.data(), static_cast<std::size_t>(result.ptr + 1 - bytes.data())});
}

/**
 * @brief Подаёт звонок: дополнять нечего, строка полна или поиск ничего не нашёл.
 */
void moka::vt::line_edit::bell()
{
    write("\a");
}

/**
 * @brief Добавляет байты в буфер вывода.
 * @param bytes Байты потока вывода.
 */
void moka::vt::line_edit::write(std::string_view bytes)
{
    if (_out_length + bytes.size() > _out.size())
        flush();
    if (bytes.size() > _out.size())
    {
        _output.write(bytes);
        return;
    }
    std::copy_n(bytes.data(), bytes.size(), _out.data() + _out_length);
    _out_length += bytes.size();
}

/**
 * @brief Отдаёт накопленный вывод получателю.
 */
void moka::vt::line_edit::flush()
{
    if (_out_length == 0)
        return;
    _output.write(std::string_view{_out.data(), _out_length});
    _out_length = 0;
}
