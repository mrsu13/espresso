#pragma once

#include "moka_log_value.h"

#include <span>
#include <string>


namespace moka::log
{

void render_message(const char *format, std::span<const moka::log::value> values,
                    std::string &text);

}
