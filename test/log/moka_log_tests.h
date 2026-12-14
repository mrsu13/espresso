#pragma once


/**
 * @file
 * @brief Наборы проверок журнала moka::log.
 */


#include "moka_test.h"


namespace moka::log::test
{

void record_tests(moka::test::context &context);
void render_tests(moka::test::context &context);
void ring_tests(moka::test::context &context);
void tags_tests(moka::test::context &context);
void timeline_tests(moka::test::context &context);
void printer_tests(moka::test::context &context);

}


// Реализация

// Открытые

/**
 * @fn void moka::log::test::record_tests(moka::test::context &context)
 * @brief Проверяет сумму CRC-32, запись и заголовок сектора в байтах.
 * @param context Счёт проверок.
 */

/**
 * @fn void moka::log::test::render_tests(moka::test::context &context)
 * @brief Проверяет значения записи и текст сообщения из них.
 * @param context Счёт проверок.
 */

/**
 * @fn void moka::log::test::ring_tests(moka::test::context &context)
 * @brief Проверяет кольцо секторов: запись, оборот, открытие после
 *        перезапуска, оборванную запись, чужую сборку и очистку.
 * @param context Счёт проверок.
 */

/**
 * @fn void moka::log::test::tags_tests(moka::test::context &context)
 * @brief Проверяет список меток.
 * @param context Счёт проверок.
 */

/**
 * @fn void moka::log::test::timeline_tests(moka::test::context &context)
 * @brief Проверяет шкалу времени журнала: продолжение, постановку часов,
 *        шаг назад.
 * @param context Счёт проверок.
 */

/**
 * @fn void moka::log::test::printer_tests(moka::test::context &context)
 * @brief Проверяет вывод журнала строками и время записей, сделанных до
 *        постановки часов.
 * @param context Счёт проверок.
 */
