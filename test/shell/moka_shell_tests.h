#pragma once


/**
 * @file
 * @brief Наборы проверок оболочки moka::shell.
 */


#include "moka_test.h"


namespace moka::shell::test
{

void line_highlighter_tests(moka::test::context &context);
void labelled_tests(moka::test::context &context);

}


// Реализация

// Открытые

/**
 * @fn void moka::shell::test::line_highlighter_tests(moka::test::context &context)
 * @brief Проверяет подсветку строки оболочки moka::shell::line_highlighter: вид ролей, слово
 *        у курсора, строки незаконченного определения, разбор только изменённой строки.
 * @param context Счёт проверок.
 */

/**
 * @fn void moka::shell::test::labelled_tests(moka::test::context &context)
 * @brief Проверяет строки сведений moka::shell::labelled: ширину столбца по самой длинной
 *        подписи в знаках UTF-8, точки до него и одну точку у подписи длиннее столбца.
 * @param context Счёт проверок.
 */
