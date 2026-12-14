/**
 * @file moka_property_key_test.cpp
 * @brief Проверки ключа свойства в NVS moka::property_key().
 */

#include "moka_property_tests.h"

#include "moka_property_key.h"

#include <cstring>
#include <string>
#include <string_view>


namespace
{

/**
 * @brief Возвращает ключ свойства строкой — для сравнения.
 * @param name Имя свойства.
 * @return Ключ.
 */
std::string key_of(std::string_view name)
{
    return std::string{moka::property_key(name).data()};
}

}


/**
 * @brief Проверяет ключ свойства в NVS.
 * @param context Счёт проверок.
 */
void moka::test::property_key_tests(moka::test::context &context)
{
    // Имя до 15 знаков — само ключ: ключи свойств, сохранённые раньше, не
    // меняются.
    context.set_case("short names are keys");
    MOKA_CHECK_EQUAL(context, key_of("video.mode"), std::string{"video.mode"});
    MOKA_CHECK_EQUAL(context, key_of("language"), std::string{"language"});
    MOKA_CHECK_EQUAL(context, key_of("wifi.network"), std::string{"wifi.network"});
    MOKA_CHECK_EQUAL(context, key_of("wifi.password"), std::string{"wifi.password"});
    MOKA_CHECK_EQUAL(context, key_of("upgrade.url"), std::string{"upgrade.url"});
    MOKA_CHECK_EQUAL(context, key_of("abcdefghijklmno"), std::string{"abcdefghijklmno"});
    MOKA_CHECK_EQUAL(context, key_of(""), std::string{});

    // Длинное имя — начало, # и хеш FNV-1a. Ключи свойств Moka записаны
    // здесь числами: под ними лежат сохранённые значения, и правило
    // менять нельзя.
    context.set_case("long names get a hash");
    MOKA_CHECK_EQUAL(context, key_of("abcdefghijklmnop"), std::string{"abcdef#068bb1f5"});
    MOKA_CHECK_EQUAL(context, key_of("upgrade.check.interval"), std::string{"upgrad#e6ae5b94"});
    MOKA_CHECK_EQUAL(context, key_of("upgrade.auto.enabled"), std::string{"upgrad#202bd1c7"});

    context.set_case("keys fit NVS");
    MOKA_CHECK_EQUAL(context,
                     static_cast<long long>(std::strlen(moka::property_key(
                         "a.very.long.property.name.that.goes.on").data())),
                     15LL);
    MOKA_CHECK(context, key_of("upgrade.check.interval") != key_of("upgrade.check.intervals"));
}
