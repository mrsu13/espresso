/**
 * @file moka_vt_line_history_test.cpp
 * @brief Проверки истории строк moka::vt::line_history и действий над UTF-8 moka::vt::utf8.
 */

#include "moka_vt_tests.h"

#include "moka_vt_config.h"
#include "moka_vt_line_history.h"
#include "moka_vt_utf8.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <string>
#include <string_view>


namespace moka::vt::test::p
{

/**
 * @brief Возвращает строки истории от самой старой к самой новой через «|».
 * @param history История.
 * @return Строки истории.
 */
std::string history_lines(const moka::vt::line_history &history)
{
    std::string text;
    for (int age = history.size() - 1; age >= 0; --age)
    {
        if (!text.empty())
            text += '|';
        text += history.line(age);
    }
    return text;
}

/**
 * @brief Записывает знак в UTF-8 через moka::vt::utf8::encode().
 * @param code_point Код знака.
 * @return Байты знака.
 */
std::string encoded(std::uint32_t code_point)
{
    std::array<char, moka::vt::utf8::MAX_BYTES> bytes{};
    const int count = moka::vt::utf8::encode(code_point, bytes);
    return std::string{bytes.data(), static_cast<std::size_t>(count)};
}

}


/**
 * @brief Проверяет действия над UTF-8.
 * @param context Счёт проверок.
 */
void moka::vt::test::utf8_tests(moka::test::context &context)
{
    context.set_case("encode");
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::encoded('a'), std::string{"a"});
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::encoded(0x0436), std::string{"ж"});
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::encoded(0x20AC), std::string{"€"});
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::encoded(0x1F600), std::string{"\xF0\x9F\x98\x80"});
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::encoded(0xD800), std::string{"\xEF\xBF\xBD"});
    MOKA_CHECK_EQUAL(context, moka::vt::test::p::encoded(0x110000), std::string{"\xEF\xBF\xBD"});

    context.set_case("steps and length");
    const std::string_view text = "aжb€";
    MOKA_CHECK_EQUAL(context, static_cast<long long>(moka::vt::utf8::next(text, 0)), 1);
    MOKA_CHECK_EQUAL(context, static_cast<long long>(moka::vt::utf8::next(text, 1)), 3);
    MOKA_CHECK_EQUAL(context, static_cast<long long>(moka::vt::utf8::next(text, 4)), 7);
    MOKA_CHECK_EQUAL(context, static_cast<long long>(moka::vt::utf8::next(text, 7)), 7);
    MOKA_CHECK_EQUAL(context, static_cast<long long>(moka::vt::utf8::previous(text, 7)), 4);
    MOKA_CHECK_EQUAL(context, static_cast<long long>(moka::vt::utf8::previous(text, 3)), 1);
    MOKA_CHECK_EQUAL(context, static_cast<long long>(moka::vt::utf8::previous(text, 0)), 0);
    MOKA_CHECK_EQUAL(context, moka::vt::utf8::length(text), 4);
    MOKA_CHECK_EQUAL(context, moka::vt::utf8::length(""), 0);

    context.set_case("printable");
    MOKA_CHECK(context, moka::vt::utf8::is_printable('a'));
    MOKA_CHECK(context, moka::vt::utf8::is_printable(0x0436));
    MOKA_CHECK(context, !moka::vt::utf8::is_printable(0x09));
    MOKA_CHECK(context, !moka::vt::utf8::is_printable(0x7F));
    MOKA_CHECK(context, !moka::vt::utf8::is_printable(0x85));
    MOKA_CHECK(context, !moka::vt::utf8::is_printable(0xDC00));
    MOKA_CHECK(context, moka::vt::utf8::is_printable_line("dup + ."));
    MOKA_CHECK(context, moka::vt::utf8::is_printable_line("ёлка €"));
    MOKA_CHECK(context, moka::vt::utf8::is_printable_line(""));
    MOKA_CHECK(context, !moka::vt::utf8::is_printable_line("tab\there"));
    MOKA_CHECK(context, !moka::vt::utf8::is_printable_line("\xD0"));
    MOKA_CHECK(context, !moka::vt::utf8::is_printable_line("\xD0z"));
    MOKA_CHECK(context, !moka::vt::utf8::is_printable_line("\xC0\xAF"));
    MOKA_CHECK(context, !moka::vt::utf8::is_printable_line("\xED\xA0\x80"));
    MOKA_CHECK(context, !moka::vt::utf8::is_printable_line("\x80"));
    MOKA_CHECK(context, !moka::vt::utf8::is_printable_line("\xC2\x85"));

    context.set_case("printable text");
    MOKA_CHECK_EQUAL(context, moka::vt::utf8::printable("Home"), std::string{"Home"});
    MOKA_CHECK_EQUAL(context, moka::vt::utf8::printable("Дом €"), std::string{"Дом €"});
    MOKA_CHECK_EQUAL(context, moka::vt::utf8::printable(""), std::string{});
    MOKA_CHECK_EQUAL(context, moka::vt::utf8::printable("a\x1b[2Jb"), std::string{"a?[2Jb"});
    MOKA_CHECK_EQUAL(context, moka::vt::utf8::printable(std::string_view{"a\0b", 3}),
                     std::string{"a?b"});
    MOKA_CHECK_EQUAL(context, moka::vt::utf8::printable("\xC2\x85x"), std::string{"?x"});
    MOKA_CHECK_EQUAL(context, moka::vt::utf8::printable("\xD0z"), std::string{"?z"});
    MOKA_CHECK_EQUAL(context, moka::vt::utf8::printable("\xF0\x9F\x98"), std::string{"???"});
    MOKA_CHECK_EQUAL(context, moka::vt::utf8::printable("\xC0\xAFok"), std::string{"??ok"});
    MOKA_CHECK_EQUAL(context, moka::vt::utf8::printable("\xF0\x9F\x98\x80!"),
                     std::string{"\xF0\x9F\x98\x80!"});

    context.set_case("decode");
    std::uint32_t code_point = 0;
    MOKA_CHECK_EQUAL(context, static_cast<long long>(moka::vt::utf8::decode("aж", 0, code_point)),
                     1);
    MOKA_CHECK_EQUAL(context, static_cast<long long>(code_point), 'a');
    MOKA_CHECK_EQUAL(context, static_cast<long long>(moka::vt::utf8::decode("aж", 1, code_point)),
                     2);
    MOKA_CHECK_EQUAL(context, static_cast<long long>(code_point), 0x0436);
    MOKA_CHECK_EQUAL(
        context, static_cast<long long>(moka::vt::utf8::decode("\xF0\x9F\x98\x80", 0, code_point)),
        4);
    MOKA_CHECK_EQUAL(context, static_cast<long long>(code_point), 0x1F600);
    MOKA_CHECK_EQUAL(context, static_cast<long long>(moka::vt::utf8::decode("\x09", 0, code_point)),
                     1);
    MOKA_CHECK_EQUAL(context, static_cast<long long>(moka::vt::utf8::decode("\xD0", 0, code_point)),
                     0);
    MOKA_CHECK_EQUAL(context,
                     static_cast<long long>(moka::vt::utf8::decode("\xC0\xAF", 0, code_point)), 0);
    MOKA_CHECK_EQUAL(
        context, static_cast<long long>(moka::vt::utf8::decode("\xED\xA0\x80", 0, code_point)), 0);
    MOKA_CHECK_EQUAL(
        context, static_cast<long long>(moka::vt::utf8::decode("\xF4\x90\x80\x80", 0, code_point)),
        0);
    MOKA_CHECK_EQUAL(context, static_cast<long long>(moka::vt::utf8::decode("\x80", 0, code_point)),
                     0);
}

/**
 * @brief Проверяет историю строк.
 * @param context Счёт проверок.
 */
void moka::vt::test::line_history_tests(moka::test::context &context)
{
    context.set_case("order");
    {
        moka::vt::line_history history{256, 16};
        MOKA_CHECK_EQUAL(context, history.size(), 0);
        MOKA_CHECK(context, history.add("one"));
        MOKA_CHECK(context, history.add("two"));
        MOKA_CHECK(context, history.add("three"));
        MOKA_CHECK_EQUAL(context, history.size(), 3);
        MOKA_CHECK_EQUAL(context, std::string{history.line(0)}, std::string{"three"});
        MOKA_CHECK_EQUAL(context, std::string{history.line(2)}, std::string{"one"});
        history.clear();
        MOKA_CHECK_EQUAL(context, history.size(), 0);
    }

    context.set_case("rejected lines");
    {
        moka::vt::line_history history{256, 16};
        MOKA_CHECK(context, !history.add(""));
        MOKA_CHECK(context, !history.add("   "));
        MOKA_CHECK(context, history.add("dup"));
        MOKA_CHECK(context, !history.add("dup"));
        MOKA_CHECK(context, history.add("swap"));
        MOKA_CHECK(context, history.add("dup"));
        MOKA_CHECK(context, !history.add("bad\r"));
        MOKA_CHECK(context, !history.add("\xD0"));
        MOKA_CHECK(context, !history.add(std::string(moka::vt::MAX_LINE_BYTES + 1, 'x')));
        MOKA_CHECK(context, history.add(std::string(moka::vt::MAX_LINE_BYTES, 'y').substr(0, 200)));
        MOKA_CHECK_EQUAL(context, history.size(), 4);
    }

    context.set_case("line capacity");
    {
        moka::vt::line_history history{256, 3};
        for (const char *line : {"a1", "a2", "a3", "a4", "a5"})
            history.add(line);
        MOKA_CHECK_EQUAL(context, moka::vt::test::p::history_lines(history),
                         std::string{"a3|a4|a5"});
    }

    context.set_case("byte capacity and wrap");
    {
        // 16 байтов: строки по 5 байтов помещаются по три, четвёртая
        // уходит в начало буфера, а конец буфера пустует.
        moka::vt::line_history history{16, 8};
        for (const char *line : {"line1", "line2", "line3"})
            history.add(line);
        MOKA_CHECK_EQUAL(context, moka::vt::test::p::history_lines(history),
                         std::string{"line1|line2|line3"});
        history.add("line4");
        MOKA_CHECK_EQUAL(context, moka::vt::test::p::history_lines(history),
                         std::string{"line2|line3|line4"});
        history.add("line5");
        MOKA_CHECK_EQUAL(context, moka::vt::test::p::history_lines(history),
                         std::string{"line3|line4|line5"});
        history.add("line6");
        MOKA_CHECK_EQUAL(context, moka::vt::test::p::history_lines(history),
                         std::string{"line4|line5|line6"});
        // Длинная строка вытесняет столько старых, сколько нужно.
        history.add("long line 12");
        MOKA_CHECK_EQUAL(context, moka::vt::test::p::history_lines(history),
                         std::string{"long line 12"});
        history.add("ab");
        MOKA_CHECK_EQUAL(context, moka::vt::test::p::history_lines(history),
                         std::string{"long line 12|ab"});
        history.add("cdef");
        MOKA_CHECK_EQUAL(context, moka::vt::test::p::history_lines(history),
                         std::string{"ab|cdef"});
        // Строка во весь буфер.
        history.add("0123456789abcdef");
        MOKA_CHECK_EQUAL(context, moka::vt::test::p::history_lines(history),
                         std::string{"0123456789abcdef"});
        history.add("x");
        MOKA_CHECK_EQUAL(context, moka::vt::test::p::history_lines(history), std::string{"x"});
    }

    context.set_case("many lines");
    {
        moka::vt::line_history history{moka::vt::HISTORY_BYTES, moka::vt::HISTORY_LINES};
        for (int i = 0; i < 2000; ++i)
            history.add("command number " + std::to_string(i));
        MOKA_CHECK(context, history.size() > 100);
        MOKA_CHECK_EQUAL(context, std::string{history.line(0)}, std::string{"command number 1999"});
        MOKA_CHECK_EQUAL(context, std::string{history.line(1)}, std::string{"command number 1998"});
        const int oldest = 2000 - history.size();
        MOKA_CHECK_EQUAL(context, std::string{history.line(history.size() - 1)},
                         "command number " + std::to_string(oldest));
    }

    context.set_case("find");
    {
        moka::vt::line_history history{256, 16};
        for (const char *line : {"2 3 + .", "words", ": sq dup * ;", "5 sq ."})
            history.add(line);
        MOKA_CHECK_EQUAL(context, history.find("sq", 0), 0);
        MOKA_CHECK_EQUAL(context, history.find("sq", 1), 1);
        MOKA_CHECK_EQUAL(context, history.find("sq", 2), -1);
        MOKA_CHECK_EQUAL(context, history.find("+", -5), 3);
        MOKA_CHECK_EQUAL(context, history.find("", 2), 2);
        MOKA_CHECK_EQUAL(context, history.find("none", 0), -1);
    }
}
