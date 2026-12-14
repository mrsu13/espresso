/**
 * @file moka_property_key.h
 * @brief Объявление ключа свойства в NVS moka::property_key().
 */

/**
 * @file moka_property_key.cpp
 * @brief Ключ свойства в NVS: имя или, у длинного имени, его начало и хеш.
 */

#include "moka_property_key.h"

#include <algorithm>
#include <cinttypes>
#include <cstdint>
#include <cstdio>


namespace moka::p
{

/** @brief Сколько первых знаков длинного имени остаётся в ключе. */
constexpr std::size_t KEY_PREFIX_SIZE = 6;

/** @brief Начальное значение хеша FNV-1a, 32 разряда. */
constexpr std::uint32_t FNV_OFFSET_BASIS = 2166136261U;

/** @brief Множитель хеша FNV-1a, 32 разряда. */
constexpr std::uint32_t FNV_PRIME = 16777619U;

}


/**
 * @brief Возвращает ключ, под которым значение свойства лежит в NVS.
 *
 * Имя не длиннее 15 знаков — само ключ. Длинное имя в ключ NVS не
 * помещается, и ключ составляется из его начала и хеша: первые 6 знаков,
 * @c # и 8 шестнадцатеричных цифр хеша FNV-1a всего имени —
 * <tt>upgrad#…</tt>, 15 знаков. Два имени с одним ключом
 * moka::base_property не допускает. Правило менять нельзя: под ключом
 * лежит сохранённое значение, и с другим ключом свойство его бы потеряло.
 *
 * @param name Имя свойства.
 * @return Ключ с нулевым байтом в конце.
 */
std::array<char, moka::PROPERTY_KEY_SIZE> moka::property_key(std::string_view name)
{
    std::array<char, moka::PROPERTY_KEY_SIZE> key{};
    if (name.size() < key.size())
    {
        std::copy(name.begin(), name.end(), key.begin());
        return key;
    }

    std::uint32_t hash = moka::p::FNV_OFFSET_BASIS;
    for (const char c : name)
    {
        hash ^= static_cast<unsigned char>(c);
        hash *= moka::p::FNV_PRIME;
    }
    std::copy_n(name.begin(), moka::p::KEY_PREFIX_SIZE, key.begin());
    key[moka::p::KEY_PREFIX_SIZE] = '#';
    std::snprintf(key.data() + moka::p::KEY_PREFIX_SIZE + 1,
                  key.size() - moka::p::KEY_PREFIX_SIZE - 1, "%08" PRIx32, hash);
    return key;
}
