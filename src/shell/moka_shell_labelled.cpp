/**
 * @file moka_shell_labelled.h
 * @brief Объявление строк сведений «подпись … значение»
 *        moka::shell::labelled.
 */

/**
 * @file moka_shell_labelled.cpp
 * @brief Строки сведений: подпись, точки до общей ширины и значение.
 */

#include "moka_shell_labelled.h"

#include "moka_vt_utf8.h"

#include <algorithm>
#include <cstddef>


/**
 * @class moka::shell::labelled
 * @brief Строки сведений «подпись … значение»: подписи дополнены точками до
 *        одной ширины, и значения стоят столбцом.
 *
 * Так выводят сведения @c .pr и @c memstat — как сведения о плате
 * (moka::app::hello()). Ширина считается в знаках UTF-8: подписи на
 * русском тоже встают столбцом.
 */


// Открытые

/**
 * @brief Считает ширину столбца подписей: самая длинная подпись, пробел и
 *        две точки.
 * @param labels Все подписи, которые встают в столбец, — и те, строк
 *        которых сейчас нет: так столбец не сдвигается.
 * @return Ширина, знакоместа.
 */
int moka::shell::labelled::width(std::initializer_list<std::string_view> labels)
{
    int longest = 0;
    for (const std::string_view label : labels)
        longest = std::max(longest, moka::vt::utf8::length(label));
    return longest + 3;
}

/**
 * @brief Строит строку сведений: подпись, точки до ширины столбца и значение.
 * @param label Подпись.
 * @param column Ширина столбца подписей с точками, знакоместа (width());
 *        точек — не меньше одной.
 * @param value Значение.
 * @return Строка с переводом строки: <tt>Имя ....... language</tt>.
 */
std::string moka::shell::labelled::line(std::string_view label, int column,
                                        std::string_view value)
{
    const int dots = std::max(column - moka::vt::utf8::length(label) - 1, 1);
    std::string text{label};
    text += ' ';
    text.append(static_cast<std::size_t>(dots), '.');
    text += ' ';
    text += value;
    text += '\n';
    return text;
}
