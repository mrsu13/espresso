#pragma once

#include <string>
#include <string_view>
#include <vector>


namespace moka::log
{

class tags
{

public:

    explicit tags(std::string_view list = {});

    bool contains(std::string_view tag) const;
    inline bool empty() const;

private:

    /** @brief Метки списка. */
    std::vector<std::string> _tags;
};

}


// Реализация

// Открытые

/**
 * @brief Говорит, пуст ли список.
 * @return @c true, если меток нет: выбраны все.
 */
bool moka::log::tags::empty() const
{
    return _tags.empty();
}
