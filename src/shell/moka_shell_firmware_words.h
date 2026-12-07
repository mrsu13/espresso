#pragma once

// ff.h есть и у FatFs из ESP-IDF, поэтому главный заголовок ff — по пути
// от src/3rdparty; остальные заголовки ff находятся по путям ff::ff.
#include <ff/src/ff.h>


namespace moka::shell
{

class forth;

class firmware_words
{

public:

    firmware_words() = delete;

    static ff_error_t register_words(ff_t *ff);

private:

    /** @brief Слова прошивки: таблица для ff_register(). */
    static const ff_native_word_t WORDS[];

    static void firmware_update(ff_t *ff);
    static void dot_firmware(ff_t *ff);
    static moka::shell::forth &shell(ff_t *ff);
};

}
