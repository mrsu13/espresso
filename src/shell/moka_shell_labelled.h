#pragma once

#include <initializer_list>
#include <string>
#include <string_view>


namespace moka::shell
{

class labelled
{

public:

    labelled() = delete;

    static int width(std::initializer_list<std::string_view> labels);
    static std::string line(std::string_view label, int column, std::string_view value);
};

}
