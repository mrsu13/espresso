/**
 * @file moka_editor_highlighter.h
 * @brief Объявление подсветки синтаксиса Форта moka::editor::highlighter.
 */

/**
 * @file moka_editor_highlighter.cpp
 * @brief Подсветка синтаксиса Форта: роли кусков текста в окне редактора.
 */

#include "moka_editor_highlighter.h"

#include <algorithm>
#include <cstdint>
#include <initializer_list>


/**
 * @class moka::editor::highlighter
 * @brief Подсветка синтаксиса Форта: роль каждого байта строк в окне редактора
 *        (раздел 8.1 документа об устройстве).
 *
 * Куски текста даёт ff (ff_scan()) — те, что видит его чтение: слова,
 * числа, строки, комментарии, сигнатуры и входы областей @c {, — так что
 * подсветка не расходится с тем, как ff скомпилирует текст. Текст
 * разбирается с начала: комментарий @c ( или область, открытые выше окна,
 * продолжаются в нём, — но только до конца окна, и о словах спрашивается
 * словарь (moka::editor::dictionary) только в окне.
 *
 * Слово — слово управления или определяющее, если словарь знает его как
 * слово немедленного исполнения (@c if, @c ;) или это одно из
 * определяющих и управляющих слов ff, которые выполняются сразу
 * (@c :, @c variable, @c exit). Слово после определяющего — @c :,
 * @c create, @c variable, @c constant, @c defer, @c array — новое имя, и
 * дальше в тексте оно известно, хотя словаря ещё нет. Слово, которого нет
 * ни в словаре, ни среди имён текста, — неизвестное.
 *
 * Разбор повторяется, только когда изменились текст, окно или словарь
 * (invalidate()); роли окна хранятся по байту. Текст, который хранит не
 * moka::editor::text, а вызывающий, — строку в редакторе строки оболочки,
 * — разбирает scan(), всякий раз заново.
 */


namespace moka::editor::p
{

/**
 * @brief Сравнивает имена, как ff: латинские буквы — без учёта регистра.
 * @param a Первое имя.
 * @param b Второе имя.
 * @return @c true, если ff считает их одним именем.
 */
bool is_same_name(std::string_view a, std::string_view b)
{
    if (a.size() != b.size())
        return false;
    for (std::size_t i = 0; i < a.size(); ++i)
    {
        const char x = a[i] >= 'A' && a[i] <= 'Z' ? static_cast<char>(a[i] - 'A' + 'a') : a[i];
        const char y = b[i] >= 'A' && b[i] <= 'Z' ? static_cast<char>(b[i] - 'A' + 'a') : b[i];
        if (x != y)
            return false;
    }
    return true;
}

/**
 * @brief Сообщает, одно ли имя из списка.
 * @param name Имя.
 * @param names Имена.
 * @return @c true, если ff считает @p name одним из них.
 */
bool is_one_of(std::string_view name, std::initializer_list<std::string_view> names)
{
    return std::any_of(names.begin(), names.end(), [name](std::string_view other)
                       { return moka::editor::p::is_same_name(name, other); });
}

/**
 * @brief Сообщает, определяющее ли это слово ff: следующее слово — новое имя.
 * @param word Слово.
 * @return @c true для @c :, @c create, @c variable, @c constant, @c defer, @c array.
 */
bool is_definer(std::string_view word)
{
    return moka::editor::p::is_one_of(word,
                                      {":", "create", "variable", "constant", "defer", "array"});
}

/**
 * @brief Сообщает, слово ли это управления или определяющее среди слов ff, которые
 *        выполняются сразу, а не при компиляции.
 *
 * Слова немедленного исполнения — @c if, @c loop, @c ; — подсветка
 * узнаёт по словарю; здесь остальные: определяющие и @c does>, выход и
 * исключения.
 *
 * @param word Слово.
 * @return @c true, если слово подсвечивается как слово управления.
 */
bool is_keyword(std::string_view word)
{
    return moka::editor::p::is_definer(word)
        || moka::editor::p::is_one_of(word,
                                      {"does>", "does-from", "immediate", "exit", "leave", "throw",
                                       "catch", "quit", "abort"});
}

}


// Открытые

/**
 * @brief Создаёт подсветку без словаря: пока его не задали, текст без подсветки.
 */
moka::editor::highlighter::highlighter()
    : _dictionary{nullptr}
    , _text{nullptr}
    , _window_start{0}
    , _window_end{0}
    , _roles{}
    , _names{}
    , _is_name_next{false}
    , _is_valid{false}
    , _revision{0}
    , _first{0}
    , _count{0}
{
}

/**
 * @brief Задаёт словарь Форта.
 * @param dictionary Словарь; должен жить, пока подсветка им пользуется;
 *        @c nullptr — подсветки нет.
 */
void moka::editor::highlighter::set_dictionary(moka::editor::dictionary *dictionary)
{
    _dictionary = dictionary;
    _is_valid = false;
}

/**
 * @brief Берёт память под роли и имена заранее, чтобы разбор её не брал.
 *
 * Без этого память растёт по мере надобности и не отдаётся. Оболочка
 * берёт её при запуске под самую длинную строку: разбор идёт на каждую
 * клавишу, а память на клавишу не берётся.
 *
 * @param window_bytes Сколько байтов бывает в окне.
 * @param names Сколько имён определяет текст; если больше, память растёт.
 */
void moka::editor::highlighter::reserve(std::size_t window_bytes, std::size_t names)
{
    _roles.reserve(window_bytes);
    _names.reserve(names);
}

/**
 * @brief Велит разобрать текст заново при следующем update(): изменился словарь.
 */
void moka::editor::highlighter::invalidate()
{
    _is_valid = false;
}

/**
 * @brief Находит роли байтов строк окна.
 *
 * Если ни текст, ни окно, ни словарь не изменились, роли прежние, и
 * разбора нет.
 *
 * @param text Текст.
 * @param first Первая строка окна.
 * @param count Сколько строк в окне; строки за концом текста не в счёт.
 */
void moka::editor::highlighter::update(const moka::editor::text &text, std::size_t first,
                                       std::size_t count)
{
    if (_is_valid && _revision == text.revision() && _first == first && _count == count)
        return;
    _is_valid = true;
    _revision = text.revision();
    _first = first;
    _count = count;

    const std::size_t lines = text.line_count();
    const std::size_t window_start =
        first < lines ? text.offset(moka::editor::position{.line = first}) : text.size();
    const std::size_t window_end = first + count < lines
        ? text.offset(moka::editor::position{.line = first + count})
        : text.size();
    scan_window(text.c_str(), window_start, window_end);
}

/**
 * @brief Находит роли байтов окна в тексте, который хранит вызывающий, — всякий раз заново.
 *
 * Так подсвечивает строку оболочка: текст — строки незаконченного
 * определения и строка, которую набирают, окно — эта строка (раздел 7.4
 * документа об устройстве).
 *
 * @param text Текст UTF-8 с нулевым байтом в конце; нужен только на время вызова.
 * @param window_start Начало окна, байты от начала текста.
 * @param window_end Конец окна, не дальше конца текста.
 */
void moka::editor::highlighter::scan(const char *text, std::size_t window_start,
                                     std::size_t window_end)
{
    // Роли теперь не от moka::editor::text: update() разберёт свой текст заново.
    _is_valid = false;
    scan_window(text, window_start, window_end);
}

/**
 * @brief Возвращает роль байта текста.
 * @param offset Смещение байта от начала текста.
 * @return Роль; вне окна последнего разбора — без роли.
 */
moka::editor::highlighter::role moka::editor::highlighter::role_at(std::size_t offset) const
{
    if (offset < _window_start || offset >= _window_end)
        return moka::editor::highlighter::role::plain;
    return _roles[offset - _window_start];
}


// Закрытые

/**
 * @brief Принимает кусок текста от ff (ff_scan_fn).
 * @param context Подсветка.
 * @param piece Кусок.
 * @return @c false, когда кусок уже за окном: разбор кончен.
 */
bool moka::editor::highlighter::visit(void *context, const ff_piece_t *piece)
{
    moka::editor::highlighter &self = *static_cast<moka::editor::highlighter *>(context);
    if (piece->start >= self._window_end)
        return false;
    self.classify(*piece);
    return true;
}

/**
 * @brief Разбирает текст с начала и отмечает роли байтов окна.
 * @param text Текст UTF-8 с нулевым байтом в конце.
 * @param window_start Начало окна, байты от начала текста.
 * @param window_end Его конец.
 */
void moka::editor::highlighter::scan_window(const char *text, std::size_t window_start,
                                            std::size_t window_end)
{
    _window_start = window_start;
    _window_end = window_end;
    _roles.assign(_window_end - _window_start, moka::editor::highlighter::role::plain);
    if (!_dictionary)
        return;

    _names.clear();
    _is_name_next = false;
    _text = text;
    ff_scan(_text, &moka::editor::highlighter::visit, this);
    _text = nullptr;
}

/**
 * @brief Находит роль куска и отмечает её в окне.
 *
 * Куски до окна только меняют то, что видно дальше: определяющее слово
 * делает следующее слово именем, а имя становится известным. Комментарий
 * между определяющим словом и именем имени не отменяет: ff его пропускает.
 *
 * @param piece Кусок.
 */
void moka::editor::highlighter::classify(const ff_piece_t &piece)
{
    const std::string_view text{_text + piece.start, piece.length};
    const bool is_visible = piece.start + piece.length > _window_start;
    moka::editor::highlighter::role role = moka::editor::highlighter::role::plain;
    switch (piece.kind)
    {
        case FF_PIECE_COMMENT:
        case FF_PIECE_SIGNATURE:
            role = moka::editor::highlighter::role::comment;
            break;

        case FF_PIECE_STRING:
            role = moka::editor::highlighter::role::string;
            _is_name_next = false;
            break;

        case FF_PIECE_NUMBER:
            role = moka::editor::highlighter::role::number;
            _is_name_next = false;
            break;

        case FF_PIECE_LOCAL:
            role = moka::editor::highlighter::role::local;
            _is_name_next = false;
            break;

        case FF_PIECE_WORD:
            if (_is_name_next)
            {
                role = moka::editor::highlighter::role::name;
                _is_name_next = false;
                _names.push_back(text);
                break;
            }
            _is_name_next = moka::editor::p::is_definer(text);
            if (is_visible)
                role = word_role(text);
            break;
    }
    if (is_visible)
        mark(piece.start, piece.length, role);
}

/**
 * @brief Находит роль слова: по именам текста и по словарю.
 * @param word Слово.
 * @return Роль.
 */
moka::editor::highlighter::role moka::editor::highlighter::word_role(std::string_view word)
{
    if (std::any_of(_names.begin(), _names.end(), [word](std::string_view name)
                    { return moka::editor::p::is_same_name(name, word); }))
        return moka::editor::highlighter::role::word;
    switch (_dictionary->find(word))
    {
        case moka::editor::dictionary::word_kind::unknown:
            return moka::editor::highlighter::role::unknown;

        case moka::editor::dictionary::word_kind::immediate:
            return moka::editor::highlighter::role::keyword;

        case moka::editor::dictionary::word_kind::word:
            break;
    }
    return moka::editor::p::is_keyword(word) ? moka::editor::highlighter::role::keyword
                                             : moka::editor::highlighter::role::word;
}

/**
 * @brief Отмечает роль байтов куска, которые в окне.
 * @param start Начало куска, байты от начала текста.
 * @param length Его длина, байты.
 * @param role Роль.
 */
void moka::editor::highlighter::mark(std::size_t start, std::size_t length,
                                     moka::editor::highlighter::role role)
{
    const std::size_t from = std::max(start, _window_start);
    const std::size_t to = std::min(start + length, _window_end);
    if (from < to)
        std::fill(_roles.begin() + static_cast<std::ptrdiff_t>(from - _window_start),
                  _roles.begin() + static_cast<std::ptrdiff_t>(to - _window_start), role);
}
