#pragma once


/**
 * @file
 * @brief Атрибуты компилятора, для которых в ESP-IDF нет макросов.
 */


/**
 * @brief Всегда встраивать функцию, в том числе метод класса.
 *
 * FORCE_INLINE_ATTR из ESP-IDF содержит @c static и для методов класса не
 * годится. Встраивание обязательно для функций, которые вызывает код в
 * IRAM: отдельная копия функции оказалась бы во флеш-памяти, недоступной
 * при записи во флеш-память.
 */
#define MOKA_ALWAYS_INLINE_ATTR __attribute__((always_inline))

/**
 * @brief Проверять аргументы функции по строке формата, как у @c printf.
 *
 * @p format_index — номер параметра со строкой формата, @p first_index —
 * номер первого аргумента, который проверяется; параметры считаются с 1.
 * Так макросы журнала @c MOKA_LOGE … @c MOKA_LOGD (moka_log.h) проверяют
 * свои аргументы при компиляции.
 */
#define MOKA_PRINTF_FORMAT_ATTR(format_index, first_index) \
    __attribute__((format(printf, format_index, first_index)))
