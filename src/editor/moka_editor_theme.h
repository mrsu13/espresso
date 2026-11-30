#pragma once


/**
 * @file
 * @brief Вид подсвеченного текста moka::editor::theme — в полноэкранном редакторе и в
 *        редакторе строки.
 */


#include "moka_editor_highlighter.h"

#include <string_view>


namespace moka::editor
{

/**
 * @brief Вид каждой роли подсветки синтаксиса: последовательность @c SGR для её текста.
 *
 * Пустая последовательность — вид текста по умолчанию. Тему выбирает
 * вызывающий по видеорежиму: сколько в нём цветов, столько ролей можно
 * различить (раздел 8.1 документа об устройстве); тема, где все роли
 * пустые, — текст без подсветки. Ту же тему берёт подсветка в редакторе
 * строки оболочки (раздел 7.4). Строки должны жить, пока живёт
 * редактор, — например, быть литералами.
 */
struct theme
{
    /** @brief Комментарий: @c ( … ) и @c \ …, а также сигнатура области @c {. */
    std::string_view comment{};

    /** @brief Строковый литерал вместе с кавычками. */
    std::string_view string{};

    /** @brief Число. */
    std::string_view number{};

    /** @brief Слово управления или определяющее слово: @c if, @c loop, @c :, @c variable. */
    std::string_view keyword{};

    /** @brief Имя, которое определяет текст: слово после определяющего — @c :, @c variable. */
    std::string_view name{};

    /** @brief Вход области @c {: имя в её сигнатуре и там, где код области им пользуется. */
    std::string_view local{};

    /** @brief Слово словаря. */
    std::string_view word{};

    /** @brief Слово, которого нет в словаре: скорее всего, опечатка. */
    std::string_view unknown{};

    inline std::string_view style(moka::editor::highlighter::role role) const;
};

}


// Реализация

// Открытые

/**
 * @brief Возвращает вид роли подсветки.
 * @param role Роль.
 * @return Последовательность @c SGR; пустая — вид по умолчанию.
 */
std::string_view moka::editor::theme::style(moka::editor::highlighter::role role) const
{
    switch (role)
    {
        case moka::editor::highlighter::role::plain:
            break;

        case moka::editor::highlighter::role::comment:
            return comment;

        case moka::editor::highlighter::role::string:
            return string;

        case moka::editor::highlighter::role::number:
            return number;

        case moka::editor::highlighter::role::keyword:
            return keyword;

        case moka::editor::highlighter::role::name:
            return name;

        case moka::editor::highlighter::role::local:
            return local;

        case moka::editor::highlighter::role::word:
            return word;

        case moka::editor::highlighter::role::unknown:
            return unknown;
    }
    return {};
}
