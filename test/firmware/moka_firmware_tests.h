#pragma once


/**
 * @file
 * @brief Наборы проверок прошивки moka::firmware, которые можно проверить
 *        без флеш-памяти.
 */


#include "moka_test.h"


namespace moka::firmware::test
{

void version_tests(moka::test::context &context);

}


// Реализация

// Открытые

/**
 * @fn void moka::firmware::test::version_tests(moka::test::context &context)
 * @brief Проверяет номер версии прошивки moka::firmware::version: разбор
 *        номера с суффиксами и без, отказ от того, что не номер, и порядок.
 * @param context Счёт проверок.
 */
