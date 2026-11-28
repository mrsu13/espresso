#pragma once


/**
 * @file
 * @brief Источник слов для дополнения moka::vt::word_source.
 */


#include <functional>
#include <string_view>


namespace moka::vt
{

/**
 * @brief Источник слов для дополнения по Tab: у него редактор строки спрашивает слова.
 *
 * Редактор строки (moka::vt::line_edit::set_word_source()) перебирает
 * слова, только когда нажат Tab, и не хранит их, поэтому варианты
 * дополнения всегда те, что есть у источника сейчас. Оболочка Форта
 * отдаёт слова словаря ff (раздел 7.4 документа об устройстве).
 */
class word_source
{

public:

    virtual ~word_source() = default;

    virtual void for_each_word(const std::function<void(std::string_view)> &visit) = 0;
};

}


// Реализация

// Открытые

/**
 * @fn void moka::vt::word_source::for_each_word(const std::function<void(std::string_view)> &visit)
 * @brief Перебирает слова для дополнения.
 *
 * Каждое слово — по одному разу, в любом порядке: варианты редактор
 * строки сортирует сам. Слово должно жить, пока редактор дополняет строку.
 *
 * @param visit Вызывается для каждого слова.
 */
