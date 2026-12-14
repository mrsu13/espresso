#pragma once

#include "moka_log_severity.h"

#include <cstdint>


namespace moka::log
{

/**
 * @brief Описатель вызова журнала: один на каждый вызов @c MOKA_LOGE …
 *        @c MOKA_LOGD.
 *
 * Описатель создаёт при компиляции макрос (moka_log.h); он постоянный и
 * лежит во флеш-памяти. Запись журнала хранит не текст сообщения, а
 * номер описателя — его адрес (moka::log::journal::site_id()), — и текст
 * собирается из строки формата описателя, только когда журнал выводят
 * (раздел 7.11 документа об устройстве).
 */
struct site
{
    /** @brief Строка формата @c printf. */
    const char *format;

    /** @brief Метка модуля — @c MOKA_LOG_TAG файла: @c "vt", @c "shell", … */
    const char *tag;

    /** @brief Файл вызова — путь от каталога проекта. */
    const char *file;

    /** @brief Строка вызова в файле. */
    std::uint16_t line;

    /** @brief Уровень сообщения. */
    moka::log::severity severity;
};

}
