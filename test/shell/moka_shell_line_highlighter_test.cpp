/**
 * @file moka_shell_line_highlighter_test.cpp
 * @brief Проверки подсветки строки оболочки moka::shell::line_highlighter.
 */

#include "moka_shell_tests.h"

#include "moka_editor_dictionary.h"
#include "moka_editor_theme.h"
#include "moka_shell_line_highlighter.h"
#include "moka_vt_config.h"
#include "moka_vt_highlight_source.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>


namespace moka::shell::test::p
{

/**
 * @brief Словарь для проверок: несколько слов ff и слова, которые добавила проверка.
 */
class test_dictionary : public moka::editor::dictionary
{

public:

    /**
     * @brief Говорит, что за слово находит имя.
     * @param name Имя.
     * @return @c if, @c then, @c ;, @c {, @c } — слова немедленного исполнения;
     *         @c :, @c dup, @c *, @c + и слова @c words — слова; остальное — неизвестно.
     */
    moka::editor::dictionary::word_kind find(std::string_view name) override
    {
        for (const std::string_view immediate : {"if", "then", ";", "{", "}"})
        {
            if (name == immediate)
                return moka::editor::dictionary::word_kind::immediate;
        }
        for (const std::string_view word : {":", "dup", "*", "+"})
        {
            if (name == word)
                return moka::editor::dictionary::word_kind::word;
        }
        if (std::find(words.begin(), words.end(), name) != words.end())
            return moka::editor::dictionary::word_kind::word;
        return moka::editor::dictionary::word_kind::unknown;
    }

    /** @brief Слова, которые определила проверка. */
    std::vector<std::string> words;
};

/**
 * @brief Вид ролей для проверок: буква вместо последовательности @c SGR.
 *
 * У слов словаря, как в настоящих темах, своего вида нет.
 */
constexpr moka::editor::theme TEST_THEME{.comment = "C",
                                         .string = "S",
                                         .number = "N",
                                         .keyword = "K",
                                         .name = "D",
                                         .local = "L",
                                         .unknown = "U"};

/** @brief Вид текста строки для проверок. */
constexpr std::string_view BASE_STYLE = "\x1b[0;41m";

/**
 * @brief Записывает вид байтов строки буквами вида — для сравнения в проверках.
 * @param highlighter Подсветка.
 * @param line Строка.
 * @param cursor Курсор; @c moka::vt::highlight_source::NO_CURSOR — строка набрана.
 * @return По букве на байт: точка — вид 0, иначе первая буква вида.
 */
std::string styles(moka::shell::line_highlighter &highlighter, std::string_view line,
                   std::size_t cursor = moka::vt::highlight_source::NO_CURSOR)
{
    std::array<std::uint8_t, moka::vt::MAX_LINE_BYTES> numbers{};
    highlighter.highlight(line, cursor, std::span{numbers.data(), line.size()});
    std::string marks;
    for (std::size_t i = 0; i < line.size(); ++i)
    {
        const std::string_view style = highlighter.style(numbers[i]);
        marks.push_back(numbers[i] == 0 ? '.' : style.empty() ? '?' : style.front());
    }
    return marks;
}

}


// Открытые

/**
 * @brief Проверяет подсветку строки оболочки.
 * @param context Счёт проверок.
 */
void moka::shell::test::line_highlighter_tests(moka::test::context &context)
{
    moka::shell::test::p::test_dictionary dictionary;

    context.set_case("line highlighter styles");
    {
        moka::shell::line_highlighter highlighter;
        highlighter.set_dictionary(&dictionary);
        highlighter.start(moka::shell::test::p::TEST_THEME, moka::shell::test::p::BASE_STYLE);
        MOKA_CHECK_EQUAL(context,
                         moka::shell::test::p::styles(highlighter, ": sq dup * nosuch 42 ;"),
                         std::string{"K.DD.......UUUUUU.NN.K"});
        // Вид 0 — вид текста строки.
        MOKA_CHECK_EQUAL(context, std::string{highlighter.style(0)},
                         std::string{moka::shell::test::p::BASE_STYLE});
    }

    context.set_case("line highlighter word at the cursor");
    {
        moka::shell::line_highlighter highlighter;
        highlighter.set_dictionary(&dictionary);
        highlighter.start(moka::shell::test::p::TEST_THEME, moka::shell::test::p::BASE_STYLE);
        // Курсор сразу за словом или в нём — слово ещё набирают.
        MOKA_CHECK_EQUAL(context, moka::shell::test::p::styles(highlighter, "dup nosuch", 10),
                         std::string{".........."});
        MOKA_CHECK_EQUAL(context, moka::shell::test::p::styles(highlighter, "dup nosuch", 7),
                         std::string{".........."});
        // В начале слова — нет.
        MOKA_CHECK_EQUAL(context, moka::shell::test::p::styles(highlighter, "dup nosuch", 4),
                         std::string{"....UUUUUU"});
        MOKA_CHECK_EQUAL(context, moka::shell::test::p::styles(highlighter, "dup nosuch"),
                         std::string{"....UUUUUU"});
        // Другие роли у курсора видны сразу.
        MOKA_CHECK_EQUAL(context, moka::shell::test::p::styles(highlighter, "if 12", 5),
                         std::string{"KK.NN"});
    }

    context.set_case("line highlighter lines of a definition");
    {
        moka::shell::line_highlighter highlighter;
        highlighter.set_dictionary(&dictionary);
        highlighter.start(moka::shell::test::p::TEST_THEME, moka::shell::test::p::BASE_STYLE);
        // Комментарий, открытый строкой выше, продолжается.
        highlighter.add_line("dup ( a comment");
        MOKA_CHECK_EQUAL(context, moka::shell::test::p::styles(highlighter, "still ) dup"),
                         std::string{"CCCCCCC...."});
        // Входы области, открытой строкой выше.
        highlighter.clear_lines();
        highlighter.add_line(": hyp { ( a b -- c )");
        MOKA_CHECK_EQUAL(context, moka::shell::test::p::styles(highlighter, "a b + } ;"),
                         std::string{"L.L...K.K"});
        // Имя, определённое строкой выше, известно.
        highlighter.clear_lines();
        highlighter.add_line(": cube");
        MOKA_CHECK_EQUAL(context, moka::shell::test::p::styles(highlighter, "dup dup * * ; cube"),
                         std::string{"............K....."});
        highlighter.clear_lines();
        MOKA_CHECK_EQUAL(context, moka::shell::test::p::styles(highlighter, "dup dup * * ; cube"),
                         std::string{"............K.UUUU"});
    }

    context.set_case("line highlighter long definitions");
    {
        moka::shell::line_highlighter highlighter;
        highlighter.set_dictionary(&dictionary);
        highlighter.start(moka::shell::test::p::TEST_THEME, moka::shell::test::p::BASE_STYLE);
        highlighter.add_line("(");
        for (int i = 0; i < 4; ++i)
            highlighter.add_line(std::string(250, 'a'));
        // Строка не поместилась: ни она, ни следующие не хранятся, и
        // комментарий для подсветки не закрыт.
        highlighter.add_line(std::string(250, 'a'));
        highlighter.add_line(")");
        MOKA_CHECK_EQUAL(context, moka::shell::test::p::styles(highlighter, "dup"),
                         std::string{"CCC"});
        highlighter.clear_lines();
        MOKA_CHECK_EQUAL(context, moka::shell::test::p::styles(highlighter, "dup"),
                         std::string{"..."});
    }

    context.set_case("line highlighter dictionary changes");
    {
        moka::shell::line_highlighter highlighter;
        highlighter.set_dictionary(&dictionary);
        highlighter.start(moka::shell::test::p::TEST_THEME, moka::shell::test::p::BASE_STYLE);
        MOKA_CHECK_EQUAL(context, moka::shell::test::p::styles(highlighter, "square"),
                         std::string{"UUUUUU"});
        // Пока набирают строку, словарь не меняется: та же строка не разбирается заново.
        dictionary.words.emplace_back("square");
        MOKA_CHECK_EQUAL(context, moka::shell::test::p::styles(highlighter, "square"),
                         std::string{"UUUUUU"});
        // Новая строка — новый разбор.
        highlighter.start(moka::shell::test::p::TEST_THEME, moka::shell::test::p::BASE_STYLE);
        MOKA_CHECK_EQUAL(context, moka::shell::test::p::styles(highlighter, "square"),
                         std::string{"......"});
        // Тема без своего вида у роли — вид 0.
        highlighter.start(moka::editor::theme{.keyword = "K"}, moka::shell::test::p::BASE_STYLE);
        MOKA_CHECK_EQUAL(context, moka::shell::test::p::styles(highlighter, "if 12 nosuch"),
                         std::string{"KK.........."});
    }
}
