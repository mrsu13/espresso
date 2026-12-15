/**
 * @file moka_shell_labelled_test.cpp
 * @brief Проверки строк сведений moka::shell::labelled.
 */

#include "moka_shell_tests.h"

#include "moka_shell_labelled.h"

#include <string>


// Открытые

/**
 * @brief Проверяет строки сведений.
 * @param context Счёт проверок.
 */
void moka::shell::test::labelled_tests(moka::test::context &context)
{
    // Подписи .pr на русском: самая длинная — «По умолчанию», 12 знаков, а
    // байтов в ней 23; столбец — она, пробел и две точки.
    const int column = moka::shell::labelled::width({"Имя", "Тип", "Значение", "По умолчанию"});
    MOKA_CHECK_EQUAL(context, column, 15);
    MOKA_CHECK_EQUAL(context, moka::shell::labelled::line("Имя", column, "language"),
                     std::string{"Имя ........... language\n"});
    MOKA_CHECK_EQUAL(context, moka::shell::labelled::line("По умолчанию", column, "\"ru\""),
                     std::string{"По умолчанию .. \"ru\"\n"});

    // Подпись длиннее столбца получает одну точку, а не ни одной.
    MOKA_CHECK_EQUAL(context, moka::shell::labelled::line("Heap lowest free", 8, "0 bytes"),
                     std::string{"Heap lowest free . 0 bytes\n"});

    // Без подписей столбец — пробел и две точки.
    MOKA_CHECK_EQUAL(context, moka::shell::labelled::width({}), 3);
}
