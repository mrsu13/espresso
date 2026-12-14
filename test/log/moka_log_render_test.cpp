/**
 * @file moka_log_render_test.cpp
 * @brief Проверки значений записи журнала и текста сообщения из них.
 */

#include "moka_log_tests.h"

#include "moka_log_render_message.h"
#include "moka_log_value_writer.h"

#include <cstdint>
#include <limits>
#include <string>


namespace moka::log::test::p
{

/**
 * @brief Собирает текст сообщения из строки формата и аргументов, как
 *        вызов журнала.
 * @tparam Args Типы аргументов.
 * @param format Строка формата.
 * @param args Аргументы.
 * @return Текст.
 */
template<typename... Args>
std::string render(const char *format, const Args &...args)
{
    moka::log::value_writer writer;
    (writer.add(args), ...);
    std::string text;
    moka::log::render_message(format, writer.values(), text);
    return text;
}

}


/**
 * @brief Проверяет значения и текст сообщения.
 * @param context Счёт проверок.
 */
void moka::log::test::render_tests(moka::test::context &context)
{
    context.set_case("render integers");
    MOKA_CHECK_EQUAL(context, moka::log::test::p::render("%d %d %u", 42, -7, 3000000000U),
                     std::string{"42 -7 3000000000"});
    MOKA_CHECK_EQUAL(context, moka::log::test::p::render("%08x|%X|%#o", 0xBEEF, 255, 8),
                     std::string{"0000beef|FF|010"});
    MOKA_CHECK_EQUAL(context, moka::log::test::p::render("%x", -1), std::string{"ffffffff"});
    MOKA_CHECK_EQUAL(context, moka::log::test::p::render("%lld %llu", 1234567890123LL,
                                                         std::numeric_limits<std::uint64_t>::max()),
                     std::string{"1234567890123 18446744073709551615"});
    MOKA_CHECK_EQUAL(context, moka::log::test::p::render("%ld|%zu|%hhu", 7L, std::size_t{9}, 200),
                     std::string{"7|9|200"});
    MOKA_CHECK_EQUAL(context, moka::log::test::p::render("%5d|%-4d|%+d", 3, 4, 5),
                     std::string{"    3|4   |+5"});

    context.set_case("render text");
    MOKA_CHECK_EQUAL(context, moka::log::test::p::render("'%s'", "abc"), std::string{"'abc'"});
    MOKA_CHECK_EQUAL(context, moka::log::test::p::render("[%5s|%-5s]", "ab", "cd"),
                     std::string{"[   ab|cd   ]"});
    MOKA_CHECK_EQUAL(context, moka::log::test::p::render("%.*s!", 2, "abcdef"),
                     std::string{"ab!"});
    MOKA_CHECK_EQUAL(context, moka::log::test::p::render("%*d", 4, 7), std::string{"   7"});
    MOKA_CHECK_EQUAL(context,
                     moka::log::test::p::render("%s", static_cast<const char *>(nullptr)),
                     std::string{"(null)"});
    MOKA_CHECK_EQUAL(context, moka::log::test::p::render("%c%c", 'o', 'k'), std::string{"ok"});
    MOKA_CHECK_EQUAL(context,
                     moka::log::test::p::render(
                         "Configuration value '%s' is out of range for %.*s.", "x", 5,
                         "int32_t and more"),
                     std::string{"Configuration value 'x' is out of range for int32."});

    context.set_case("render reals and pointers");
    MOKA_CHECK_EQUAL(context, moka::log::test::p::render("%.2f %g", 3.25, 1.5F),
                     std::string{"3.25 1.5"});
    MOKA_CHECK_EQUAL(context,
                     moka::log::test::p::render("%p",
                                                reinterpret_cast<const void *>(std::uintptr_t{
                                                    0x1234})),
                     std::string{"0x1234"});

    context.set_case("render odd formats");
    MOKA_CHECK_EQUAL(context, moka::log::test::p::render("100%% done"),
                     std::string{"100% done"});
    MOKA_CHECK_EQUAL(context, moka::log::test::p::render("%d and %d", 1),
                     std::string{"1 and ?"});
    MOKA_CHECK_EQUAL(context, moka::log::test::p::render("%d", 1, 2), std::string{"1"});
    MOKA_CHECK_EQUAL(context, moka::log::test::p::render("%y %d", 3), std::string{"%y 3"});
    MOKA_CHECK_EQUAL(context, moka::log::test::p::render("tail %"), std::string{"tail %"});
    MOKA_CHECK_EQUAL(context, moka::log::test::p::render("%d", "abc"), std::string{"?"});

    context.set_case("value writer limits");
    const std::string long_text(300, 'a');
    moka::log::value_writer writer;
    writer.add(long_text.c_str());
    writer.add(1);
    MOKA_CHECK_EQUAL(context, static_cast<long long>(writer.values().size()), 1);
    MOKA_CHECK_EQUAL(context, writer.values()[0].size, 231);

    moka::log::value_writer many;
    for (int i = 0; i < 20; ++i)
        many.add(i);
    MOKA_CHECK_EQUAL(context, static_cast<long long>(many.values().size()),
                     static_cast<long long>(moka::log::MAX_VALUES));
    MOKA_CHECK_EQUAL(context, many.values()[15].data[0], 15);
}
