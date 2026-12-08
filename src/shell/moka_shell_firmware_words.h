#pragma once

// ff.h есть и у FatFs из ESP-IDF, поэтому главный заголовок ff — по пути
// от src/3rdparty; остальные заголовки ff находятся по путям ff::ff.
#include <ff/src/ff.h>

#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <string_view>


namespace moka::shell
{

class forth;

class firmware_words
{

public:

    firmware_words() = delete;

    static ff_error_t register_words(ff_t *ff);

private:

    /**
     * @brief Читает следующий кусок образа прошивки — из файла или из сети.
     *
     * Кладёт в @c data, сколько есть, но не больше её размера, и возвращает
     * число байтов: 0 — образ кончился; меньше нуля — ошибка, и тогда её
     * текст — в @c error.
     */
    using image_reader = std::function<long(std::span<std::uint8_t> data, std::string &error)>;

    /** @brief Слова прошивки: таблица для ff_register(). */
    static const ff_native_word_t WORDS[];

    static void firmware_update(ff_t *ff);
    static void update_from_file(ff_t *ff, const char *path);
    static void update_from_url(ff_t *ff, const char *url);
    static bool install(ff_t *ff, std::string_view source, long size, const image_reader &read);
    static long fill(const image_reader &read, std::span<std::uint8_t> chunk, std::string &error);
    static void dot_firmware(ff_t *ff);
    static moka::shell::forth &shell(ff_t *ff);
};

}
