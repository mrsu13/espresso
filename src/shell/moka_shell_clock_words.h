#pragma once

// ff.h есть и у FatFs из ESP-IDF, поэтому главный заголовок ff — по пути
// от src/3rdparty; остальные заголовки ff находятся по путям ff::ff.
#include <ff/src/ff.h>


namespace moka::shell
{

class forth;

class clock_words
{

public:

    clock_words() = delete;

    static ff_error_t register_words(ff_t *ff);

private:

    /** @brief Слова часов: таблица для ff_register(). */
    static const ff_native_word_t WORDS[];

    static void dot_clock(ff_t *ff);
    static void clock_store(ff_t *ff);
    static moka::shell::forth &shell(ff_t *ff);
};

}
