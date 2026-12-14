#pragma once


/**
 * @file
 * @brief Наборы проверок часов moka::clock.
 */


#include "moka_test.h"


namespace moka::clock::test
{

void local_time_tests(moka::test::context &context);

}


// Реализация

// Открытые

/**
 * @fn void moka::clock::test::local_time_tests(moka::test::context &context)
 * @brief Проверяет разбор и вывод местного времени в поясе POSIX TZ.
 * @param context Счёт проверок.
 */
