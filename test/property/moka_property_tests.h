#pragma once


/**
 * @file
 * @brief Наборы проверок свойств moka::base_property, которые можно
 *        проверить без NVS.
 */


#include "moka_test.h"


namespace moka::test
{

void property_key_tests(moka::test::context &context);

}


// Реализация

// Открытые

/**
 * @fn void moka::test::property_key_tests(moka::test::context &context)
 * @brief Проверяет ключ свойства в NVS moka::property_key(): короткое имя —
 *        само ключ, длинное — его начало и хеш, и ключи свойств Moka не
 *        меняются.
 * @param context Счёт проверок.
 */
