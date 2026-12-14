#pragma once

#include "moka_firmware_install_result.h"
#include "moka_firmware_installer.h"
#include "moka_net_http_download.h"

// ff.h есть и у FatFs из ESP-IDF, поэтому главный заголовок ff — по пути
// от src/3rdparty; остальные заголовки ff находятся по путям ff::ff.
#include <ff/src/ff.h>

#include <esp_app_desc.h>

#include <string_view>


namespace moka::shell
{

class forth;

class firmware_words
{

public:

    firmware_words() = delete;

    static ff_error_t register_words(ff_t *ff);
    static void report_upgrade(ff_t *ff);

private:

    /** @brief Слова прошивки: таблица для ff_register(). */
    static const ff_native_word_t WORDS[];

    static void firmware_update(ff_t *ff);
    static void upgrade_check(ff_t *ff);
    static void dot_firmware(ff_t *ff);
    static void update_from_file(ff_t *ff, const char *path);
    static void update_from_url(ff_t *ff, const char *url);
    static bool is_wifi_connected(ff_t *ff);
    static bool lock_slot(ff_t *ff);
    static bool open_download(ff_t *ff, moka::net::http_download &download,
                              std::string_view name);
    static moka::firmware::installer::reader_fn download_reader(
        ff_t *ff, moka::net::http_download &download);
    static void describe_image(ff_t *ff, const esp_app_desc_t &app);
    static moka::firmware::install_result install(ff_t *ff, moka::firmware::installer &installer,
                                                  std::string_view source, long size,
                                                  const moka::firmware::installer::reader_fn &read);
    static moka::shell::forth &shell(ff_t *ff);
};

}
