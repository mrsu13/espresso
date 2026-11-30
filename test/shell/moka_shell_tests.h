#pragma once


/**
 * @file
 * @brief Наборы проверок оболочки moka::shell.
 */


#include "moka_test.h"


namespace moka::shell::test
{

void line_highlighter_tests(moka::test::context &context);

}


// Реализация

// Открытые

/**
 * @fn void moka::shell::test::line_highlighter_tests(moka::test::context &context)
 * @brief Проверяет подсветку строки оболочки moka::shell::line_highlighter: вид ролей, слово
 *        у курсора, строки незаконченного определения, разбор только изменённой строки.
 * @param context Счёт проверок.
 */
