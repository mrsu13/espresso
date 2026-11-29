#pragma once


/**
 * @file
 * @brief Наборы проверок полноэкранного редактора moka::editor.
 */


#include "moka_test.h"


namespace moka::editor::test
{

void text_tests(moka::test::context &context);
void undo_history_tests(moka::test::context &context);
void highlighter_tests(moka::test::context &context);
void editor_tests(moka::test::context &context);

}


// Реализация

// Открытые

/**
 * @fn void moka::editor::test::text_tests(moka::test::context &context)
 * @brief Проверяет текст редактора moka::editor::text: строки, места, правки, слова, столбцы.
 * @param context Счёт проверок.
 */

/**
 * @fn void moka::editor::test::undo_history_tests(moka::test::context &context)
 * @brief Проверяет историю правок moka::editor::undo_history: слияние шагов, отмену и
 *        возврат, сохранённое состояние, предел памяти.
 * @param context Счёт проверок.
 */

/**
 * @fn void moka::editor::test::highlighter_tests(moka::test::context &context)
 * @brief Проверяет подсветку синтаксиса moka::editor::highlighter со словарём настоящего ff:
 *        роли, имена и входы областей, окно, изменения словаря.
 * @param context Счёт проверок.
 */

/**
 * @fn void moka::editor::test::editor_tests(moka::test::context &context)
 * @brief Проверяет полноэкранный редактор moka::editor::editor по тому, что он вывел на экран.
 * @param context Счёт проверок.
 */
