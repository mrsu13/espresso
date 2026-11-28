/**
 * @file
 * @brief Вид текста moka::vt::style: последовательность SGR, которая его задаёт.
 */


#include "moka_vt_style.h"

#include <algorithm>
#include <cstdio>
#include <initializer_list>
#include <utility>


// Открытые

/**
 * @brief Возвращает последовательность @c SGR, которая задаёт этот вид текста целиком.
 *
 * Сначала сброс (@c SGR 0), затем признаки и цвета, отличные от исходных:
 * после неё вид текста — ровно этот, что бы ни было задано до неё. Она
 * нужна тому, кто выводит свой цветной текст посреди чужого, — оболочке,
 * чтобы после её приглашения и сообщений вернулись цвета программы. Коды —
 * те, что понимает и терминал ПК: 30–37 и 90–97 для цвета текста, 40–47 и
 * 100–107 для фона.
 *
 * @param buffer Куда записать последовательность.
 * @return Последовательность в @p buffer.
 */
std::string_view moka::vt::style::sgr(std::span<char, SGR_SIZE> buffer) const
{
    std::size_t length = 0;
    const auto add = [&buffer, &length](const char *format, int value)
    {
        const int written =
            std::snprintf(buffer.data() + length, buffer.size() - length, format, value);
        if (written > 0)
            length = std::min(length + static_cast<std::size_t>(written), buffer.size() - 1);
    };

    add("\x1b[%d", 0);
    for (const auto &[is_set, code] :
         {std::pair{bold, 1}, std::pair{dim, 2}, std::pair{italic, 3}, std::pair{underlined, 4},
          std::pair{inverse, 7}, std::pair{hidden, 8}})
    {
        if (is_set)
            add(";%d", code);
    }
    if (foreground != moka::vt::DEFAULT_FOREGROUND)
        add(";%d", foreground < 8 ? 30 + foreground : 90 + foreground - 8);
    if (background != moka::vt::DEFAULT_BACKGROUND)
        add(";%d", background < 8 ? 40 + background : 100 + background - 8);
    add("%c", 'm');
    return {buffer.data(), length};
}
