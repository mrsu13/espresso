/**
 * @file moka_editor_highlighter_test.cpp
 * @brief Проверки подсветки синтаксиса moka::editor::highlighter со словарём настоящего ff.
 */

#include "moka_editor_tests.h"

#include "moka_editor_dictionary.h"
#include "moka_editor_highlighter.h"
#include "moka_editor_position.h"
#include "moka_editor_text.h"

#include <ff/src/ff.h>
#include <ff_platform.h>

#include <cstdarg>
#include <cstddef>
#include <memory>
#include <string>
#include <string_view>


namespace moka::editor::test::p
{

/**
 * @brief Вывод движка для проверок: ничего не выводит.
 * @param context Не нужен.
 * @param format Формат @c printf.
 * @param args Аргументы.
 * @return 0.
 */
int quiet_print(void *context, const char *format, va_list args)
{
    static_cast<void>(context);
    static_cast<void>(format);
    static_cast<void>(args);
    return 0;
}

/**
 * @brief Сообщения движка для проверок: ничего не выводит.
 * @param context Не нужен.
 * @param error Код сообщения.
 * @param format Формат @c printf.
 * @param args Аргументы.
 * @return 0.
 */
int quiet_trace(void *context, ff_error_t error, const char *format, va_list args)
{
    static_cast<void>(context);
    static_cast<void>(error);
    static_cast<void>(format);
    static_cast<void>(args);
    return 0;
}

/**
 * @brief Словарь для проверок: словарь настоящего движка ff, как у оболочки.
 */
class forth_dictionary : public moka::editor::dictionary
{

public:

    forth_dictionary();

    moka::editor::dictionary::word_kind find(std::string_view name) override;
    void evaluate(const char *source);

private:

    /** @brief Движок: встроенные слова ff и слова, которые определила проверка. */
    std::unique_ptr<ff_t, void (*)(ff_t *)> _ff;
};

/**
 * @brief Записывает роли байтов строки буквами — для сравнения в проверках.
 *
 * Пробел — без роли, @c c — комментарий, @c s — строка, @c n — число,
 * @c k — слово управления, @c d — новое имя, @c l — вход области,
 * @c w — слово, @c u — неизвестное слово.
 *
 * @param highlighter Подсветка.
 * @param text Текст.
 * @param line Строка.
 * @return По букве на байт строки.
 */
std::string roles(const moka::editor::highlighter &highlighter, const moka::editor::text &text,
                  std::size_t line)
{
    constexpr std::string_view LETTERS = " csnkdlwu";
    std::string marks;
    const std::size_t start = text.offset(moka::editor::position{.line = line});
    for (std::size_t i = 0; i < text.line(line).size(); ++i)
        marks.push_back(LETTERS[static_cast<std::size_t>(highlighter.role_at(start + i))]);
    return marks;
}

}


/**
 * @brief Создаёт движок со встроенными словами; выводить ему некуда.
 */
moka::editor::test::p::forth_dictionary::forth_dictionary()
    : _ff{nullptr, &ff_free}
{
    ff_platform_t platform{};
    platform.vprintf = &moka::editor::test::p::quiet_print;
    platform.vtracef = &moka::editor::test::p::quiet_trace;
    _ff.reset(ff_new(&platform));
}

/**
 * @brief Говорит, что за слово находит имя, как оболочка: по ff_lookup().
 * @param name Имя.
 * @return Что за слово.
 */
moka::editor::dictionary::word_kind
moka::editor::test::p::forth_dictionary::find(std::string_view name)
{
    const std::string text{name};
    ff_word_info_t info{};
    if (!ff_lookup(_ff.get(), text.c_str(), &info))
        return moka::editor::dictionary::word_kind::unknown;
    return (info.flags & FF_WORD_IMMEDIATE) ? moka::editor::dictionary::word_kind::immediate
                                            : moka::editor::dictionary::word_kind::word;
}

/**
 * @brief Выполняет текст в движке — например, определяет слово.
 * @param source Текст Форта.
 */
void moka::editor::test::p::forth_dictionary::evaluate(const char *source)
{
    ff_eval(_ff.get(), source);
}


/**
 * @brief Проверяет подсветку синтаксиса.
 * @param context Счёт проверок.
 */
void moka::editor::test::highlighter_tests(moka::test::context &context)
{
    moka::editor::test::p::forth_dictionary dictionary;

    context.set_case("highlighter roles");
    {
        moka::editor::text text;
        text.set(": sq ( n -- n*n ) dup * nosuch 42 \"s\" ;\nDUP IF variable v exit");
        moka::editor::highlighter highlighter;
        highlighter.set_dictionary(&dictionary);
        highlighter.update(text, 0, 2);
        MOKA_CHECK_EQUAL(context, moka::editor::test::p::roles(highlighter, text, 0),
                         std::string{"k dd cccccccccccc www w uuuuuu nn sss k"});
        MOKA_CHECK_EQUAL(context, moka::editor::test::p::roles(highlighter, text, 1),
                         std::string{"www kk kkkkkkkk d kkkk"});
    }

    context.set_case("highlighter names and locals");
    {
        moka::editor::text text;
        text.set(": a 1 ; : b a ;\n: f { ( x -- y ) x 1 + } ;");
        moka::editor::highlighter highlighter;
        highlighter.set_dictionary(&dictionary);
        highlighter.update(text, 0, 2);
        MOKA_CHECK_EQUAL(context, moka::editor::test::p::roles(highlighter, text, 0),
                         std::string{"k d n k k d w k"});
        MOKA_CHECK_EQUAL(context, moka::editor::test::p::roles(highlighter, text, 1),
                         std::string{"k d k c l cc c c l n w k k"});
    }

    context.set_case("highlighter window");
    {
        moka::editor::text text;
        text.set("( open\ncomment ) dup\n:\nname\nmore");
        moka::editor::highlighter highlighter;
        highlighter.set_dictionary(&dictionary);
        highlighter.update(text, 1, 2);
        MOKA_CHECK_EQUAL(context, moka::editor::test::p::roles(highlighter, text, 1),
                         std::string{"ccccccccc www"});
        MOKA_CHECK_EQUAL(context, moka::editor::test::p::roles(highlighter, text, 2),
                         std::string{"k"});
        // Строки вне окна — без ролей.
        MOKA_CHECK_EQUAL(context, moka::editor::test::p::roles(highlighter, text, 0),
                         std::string(6, ' '));
        MOKA_CHECK_EQUAL(context, moka::editor::test::p::roles(highlighter, text, 3),
                         std::string(4, ' '));
        // Определяющее слово выше окна делает имя в окне именем.
        highlighter.update(text, 3, 1);
        MOKA_CHECK_EQUAL(context, moka::editor::test::p::roles(highlighter, text, 3),
                         std::string{"dddd"});
        // Окно за концом текста.
        highlighter.update(text, 4, 3);
        MOKA_CHECK_EQUAL(context, moka::editor::test::p::roles(highlighter, text, 4),
                         std::string{"uuuu"});
    }

    context.set_case("highlighter dictionary changes");
    {
        moka::editor::text text;
        text.set("square");
        moka::editor::highlighter highlighter;
        highlighter.update(text, 0, 1);
        // Без словаря подсветки нет.
        MOKA_CHECK_EQUAL(context, moka::editor::test::p::roles(highlighter, text, 0),
                         std::string(6, ' '));
        highlighter.set_dictionary(&dictionary);
        highlighter.update(text, 0, 1);
        MOKA_CHECK_EQUAL(context, moka::editor::test::p::roles(highlighter, text, 0),
                         std::string{"uuuuuu"});
        // Слово определили: подсветка видит его, когда её об этом известили.
        dictionary.evaluate(": square dup * ;");
        highlighter.update(text, 0, 1);
        MOKA_CHECK_EQUAL(context, moka::editor::test::p::roles(highlighter, text, 0),
                         std::string{"uuuuuu"});
        highlighter.invalidate();
        highlighter.update(text, 0, 1);
        MOKA_CHECK_EQUAL(context, moka::editor::test::p::roles(highlighter, text, 0),
                         std::string{"wwwwww"});
        // Правка текста — новый разбор.
        text.insert(moka::editor::position{.line = 0, .byte = 6}, " cube");
        highlighter.update(text, 0, 1);
        MOKA_CHECK_EQUAL(context, moka::editor::test::p::roles(highlighter, text, 0),
                         std::string{"wwwwww uuuu"});
    }

    context.set_case("highlighter caller's text");
    {
        moka::editor::text text;
        text.set("dup nosuch");
        moka::editor::highlighter highlighter;
        highlighter.set_dictionary(&dictionary);
        highlighter.update(text, 0, 1);
        // Текст вызывающего — строки определения и строка, окно — строка.
        const std::string source{": half 2 / ;\nhalf nosuch"};
        const std::size_t start = source.find('\n') + 1;
        highlighter.scan(source.c_str(), start, source.size());
        std::string marks;
        for (std::size_t i = start; i < source.size(); ++i)
            marks.push_back(" csnkdlwu"[static_cast<std::size_t>(highlighter.role_at(i))]);
        MOKA_CHECK_EQUAL(context, marks, std::string{"wwww uuuuuu"});
        MOKA_CHECK(context, highlighter.role_at(0) == moka::editor::highlighter::role::plain);
        // После scan() update() разбирает свой текст заново, хотя он и окно те же.
        highlighter.update(text, 0, 1);
        MOKA_CHECK_EQUAL(context, moka::editor::test::p::roles(highlighter, text, 0),
                         std::string{"www uuuuuu"});
    }
}
