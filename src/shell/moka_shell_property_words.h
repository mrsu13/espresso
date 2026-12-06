#pragma once

#include "moka_base_property.h"

// ff.h есть и у FatFs из ESP-IDF, поэтому главный заголовок ff — по пути
// от src/3rdparty; остальные заголовки ff находятся по путям ff::ff.
#include <ff/src/ff.h>

#include <esp_err.h>

#include <string>
#include <string_view>


namespace moka::shell
{

class forth;

class property_words
{

public:

    property_words() = delete;

    static ff_error_t register_words(ff_t *ff);

private:

    static const ff_native_word_t WORDS[];

    static void pr_fetch(ff_t *ff);
    static void pr_store(ff_t *ff);
    static void dot_pr(ff_t *ff);
    static void pr_reset(ff_t *ff);
    static void dot_langs(ff_t *ff);
    static moka::base_property *pop_property(ff_t *ff);
    static void report_change(ff_t *ff, const moka::base_property &property, esp_err_t err);
    static std::string title(ff_t *ff, const moka::base_property &property);
    static std::string format(const moka::property_variant &value);
    static std::string labelled(std::string_view label, int width, std::string_view value);
    static moka::shell::forth &shell(ff_t *ff);
};

}
