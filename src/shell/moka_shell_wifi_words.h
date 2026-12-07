#pragma once

// ff.h есть и у FatFs из ESP-IDF, поэтому главный заголовок ff — по пути
// от src/3rdparty; остальные заголовки ff находятся по путям ff::ff.
#include <ff/src/ff.h>


namespace moka::shell
{

class forth;

class wifi_words
{

public:

    wifi_words() = delete;

    static ff_error_t register_words(ff_t *ff);
    static void report_change(ff_t *ff);

private:

    /** @brief Слова Wi-Fi: таблица для ff_register(). */
    static const ff_native_word_t WORDS[];

    static void dot_wifi(ff_t *ff);
    static void wifi_connect(ff_t *ff);
    static void wifi_disconnect(ff_t *ff);
    static moka::shell::forth &shell(ff_t *ff);
};

}
