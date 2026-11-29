#pragma once


/**
 * @file
 * @brief Словарь Форта для подсветки синтаксиса moka::editor::dictionary.
 */


#include <string_view>


namespace moka::editor
{

/**
 * @brief Словарь Форта: у него подсветка синтаксиса спрашивает, что за слово находит имя.
 *
 * Подсветка (moka::editor::highlighter) спрашивает о словах, видных на
 * экране, всякий раз, когда меняется текст или окно, и не хранит
 * ответов, так что слово, определённое сохранением, сразу выглядит
 * известным. Словарь — у вызывающего: оболочка Форта спрашивает ff, не
 * отмечая слова использованными (раздел 8.1 документа об устройстве).
 */
class dictionary
{

public:

    /** @brief Что за слово находит имя. */
    enum class word_kind
    {
        /** @brief Имя не находит слова. */
        unknown,

        /** @brief Слово, которое выполняется, когда до него дойдёт код. */
        word,

        /** @brief Слово немедленного исполнения: выполняется и при компиляции — @c if, @c ;. */
        immediate,
    };

    virtual ~dictionary() = default;

    virtual moka::editor::dictionary::word_kind find(std::string_view name) = 0;
};

}


// Реализация

// Открытые

/**
 * @fn moka::editor::dictionary::word_kind moka::editor::dictionary::find(std::string_view name)
 * @brief Говорит, что за слово находит имя, как его находит интерпретатор Форта.
 * @param name Имя; действительно до возврата.
 * @return Что за слово.
 */
