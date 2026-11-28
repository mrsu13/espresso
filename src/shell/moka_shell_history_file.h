#pragma once

#include "moka_non_copyable.h"
#include "moka_sdcard.h"
#include "moka_vt_line_history.h"

#include <array>
#include <string_view>


namespace moka::shell
{

class history_file : moka::non_copyable
{

public:

    explicit history_file(const moka::sd_card &sd_card);

    void load(moka::vt::line_history &history);
    void append(std::string_view line);

private:

    void rewrite(const moka::vt::line_history &history);
    void fail(const char *action);

    /** @brief Карта памяти, на которой лежит файл; живёт дольше объекта. */
    const moka::sd_card &_sd_card;

    /** @brief Путь к файлу: точка монтирования карты и имя файла; пусто, пока load() его не задала. */
    std::array<char, 32> _path;

    /** @brief Дописываются ли строки в файл: карта смонтирована, и ошибок записи не было. */
    bool _is_writable;
};

}
