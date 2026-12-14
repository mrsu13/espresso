#pragma once


/**
 * @file
 * @brief Журнал Moka: макросы @c MOKA_LOGE … @c MOKA_LOGD с меткой файла.
 *
 * Файл, который пишет в журнал, задаёт свою метку — @c MOKA_LOG_TAG в
 * безымянном пространстве имён — и пишет макросами @c MOKA_LOGE …
 * @c MOKA_LOGD, не называя метку в каждом вызове:
 *
 * @code
 * namespace
 * {
 *
 * constexpr const char *MOKA_LOG_TAG = "sdcard";
 *
 * }
 *
 * MOKA_LOGE("Failed to mount filesystem: %s.", esp_err_to_name(ret));
 * @endcode
 *
 * Макрос создаёт при компиляции описатель вызова (moka::log::site) —
 * строку формата, метку, файл, строку и уровень, — и передаёт аргументы
 * журналу (moka::log::journal::write()). Журнал решает, выводить ли
 * сообщение на экран и в последовательный порт и записывать ли его во
 * флеш-память: по уровню и по свойствам @c log.debug.enabled и
 * @c log.debug.tags (раздел 7.11 документа об устройстве). Аргументы
 * компилятор проверяет по строке формата, как у @c printf.
 *
 * Макросы — только для файлов .cpp: встроенная функция заголовка взяла бы
 * метку файла, который включил заголовок. Обработчики прерываний в журнал
 * не пишут.
 */


#include "moka_attributes.h"
#include "moka_log_journal.h"
#include "moka_log_severity.h"
#include "moka_log_site.h"


namespace moka::log
{

inline void check_format(const char *format, ...) MOKA_PRINTF_FORMAT_ATTR(1, 2);

}


/**
 * @brief Пишет в журнал сообщение уровня @p severity с меткой файла
 *        @c MOKA_LOG_TAG — общая часть макросов @c MOKA_LOGE …
 *        @c MOKA_LOGD.
 *
 * Описатель вызова — постоянный объект во флеш-памяти; запись журнала
 * хранит его адрес. Ветка @c if @c (false) не выполняется: по ней
 * компилятор проверяет аргументы по строке формата.
 */
#define MOKA_LOG_AT(severity, format, ...)                                                        \
    do                                                                                            \
    {                                                                                             \
        static constexpr moka::log::site moka_log_site{format, MOKA_LOG_TAG, __FILE__, __LINE__,  \
                                                       severity};                                 \
        if (false)                                                                                \
            moka::log::check_format(format __VA_OPT__(, ) __VA_ARGS__);                          \
        moka::log::journal::write(moka_log_site __VA_OPT__(, ) __VA_ARGS__);                     \
    } while (false)

/** @brief Ошибка в журнал с меткой файла @c MOKA_LOG_TAG. */
#define MOKA_LOGE(format, ...) \
    MOKA_LOG_AT(moka::log::severity::error, format __VA_OPT__(, ) __VA_ARGS__)

/** @brief Предупреждение в журнал с меткой файла @c MOKA_LOG_TAG. */
#define MOKA_LOGW(format, ...) \
    MOKA_LOG_AT(moka::log::severity::warning, format __VA_OPT__(, ) __VA_ARGS__)

/** @brief Сведения в журнал с меткой файла @c MOKA_LOG_TAG. */
#define MOKA_LOGI(format, ...) \
    MOKA_LOG_AT(moka::log::severity::info, format __VA_OPT__(, ) __VA_ARGS__)

/** @brief Отладочное сообщение в журнал с меткой файла @c MOKA_LOG_TAG. */
#define MOKA_LOGD(format, ...) \
    MOKA_LOG_AT(moka::log::severity::debug, format __VA_OPT__(, ) __VA_ARGS__)


// Реализация

// Открытые

/**
 * @fn void moka::log::check_format(const char *format, ...)
 * @brief Ничего не делает: её вызов в невыполняемой ветке макроса
 *        @c MOKA_LOG_AT даёт компилятору проверить аргументы по строке
 *        формата.
 * @param format Строка формата @c printf.
 */
void moka::log::check_format(const char *, ...)
{
}
