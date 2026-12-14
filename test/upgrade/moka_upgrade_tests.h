#pragma once


/**
 * @file
 * @brief Наборы проверок обновления прошивки moka::upgrade.
 */


#include "moka_test.h"


namespace moka::upgrade::test
{

void board_versions_tests(moka::test::context &context);

}


// Реализация

// Открытые

/**
 * @fn void moka::upgrade::test::board_versions_tests(moka::test::context &context)
 * @brief Проверяет решение, ставить ли найденную прошивку,
 *        moka::upgrade::board_versions::judge(): проект, номер версии,
 *        записанная и не запустившаяся прошивка.
 * @param context Счёт проверок.
 */
