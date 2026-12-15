/**
 * @file moka_shell_property_words.h
 * @brief Объявление слов свойств moka::shell::property_words.
 */

/**
 * @file moka_shell_property_words.cpp
 * @brief Слова Форта для свойств: слово каждого свойства, список, чтение, запись и сброс.
 */

#include "moka_shell_property_words.h"

#include "moka_shell_forth.h"
#include "moka_vt_utf8.h"

// Таблицы ff рисует libfort; её заголовок — по пути от src/3rdparty, как
// главный заголовок ff.
#include <ff/src/3rdparty/fort/fort.h>

#include <algorithm>
#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <initializer_list>
#include <string_view>
#include <variant>


namespace moka::shell::p
{

/** @brief Код исключения: неверный числовой аргумент, как в стандарте Forth. */
constexpr std::int64_t INVALID_ARGUMENT = -24;

/** @brief Код исключения: не хватило памяти, как у @c allocate в стандарте Forth и у ff. */
constexpr std::int64_t ALLOCATE_ERROR = -59;

/**
 * @brief Ширина текста ячейки таблицы libfort, знакоместа.
 *
 * Каждый знак шрифта терминала занимает одно знакоместо, поэтому ширина —
 * число знаков UTF-8 (moka::vt::utf8::length()). Функцию libfort держит
 * одну на всех, и ff, когда рисует свою таблицу, ставит свою: та считает
 * так же, но её не вызвать отсюда.
 *
 * @param begin Начало текста.
 * @param end Конец текста, не включая.
 * @param width Ширина.
 * @return 0 — ширина посчитана.
 */
int table_text_width(const void *begin, const void *end, std::size_t *width)
{
    const char *const first = static_cast<const char *>(begin);
    const std::size_t size = static_cast<std::size_t>(static_cast<const char *>(end) - first);
    *width = static_cast<std::size_t>(moka::vt::utf8::length(std::string_view{first, size}));
    return 0;
}

}


/**
 * @class moka::shell::property_words
 * @brief Слова Форта для свойств (раздел 7.8 документа об устройстве).
 *
 * Свойство — настройка программы, которая помнится после перезапуска
 * (moka::base_property). Каждое свойство — слово с его именем
 * (@c video.mode), постоянная ff_register_constant(), которая кладёт
 * описатель свойства — его адрес; @c man выводит справку свойства.
 * @c pr@, @c pr! и @c pr-reset берут описатель со стека, поэтому работают
 * и в определениях: <tt>3 video.mode pr!</tt> — как <tt>3 x !</tt>.
 * @c .pr выводит все свойства таблицей, как ff выводит свои: номер,
 * название полужирным и под ним сведения о свойстве по строке — имя,
 * тип, значение, если оно не значение по умолчанию, и значение по
 * умолчанию. @c .langs выводит значения свойства
 * @c language — языки, на которых у ff есть тексты.
 *
 * Значение — того вида, что у свойства: целое — на стеке данных,
 * вещественное число — на стеке вещественных чисел, строка — адресом, как
 * у строкового литерала, а логическое значение — флагом на стеке данных:
 * −1 или 0, задаёт же его любое число, 0 — ложь. Число, которое не
 * описатель свойства, и недопустимое значение — ошибка −24, неверный
 * числовой аргумент, как в стандарте. Значение, которое не удалось
 * сохранить в NVS, всё равно действует — до перезапуска, — и оболочка
 * предупреждает об этом.
 */


const ff_native_word_t moka::shell::property_words::WORDS[] = {
    FF_NATIVE(".pr", &moka::shell::property_words::dot_pr,
              "( -- )" FF_SEE_ALSO("pr@ pr! pr-reset") "  "
              FF_TR_EN("List the properties\n"
                       "Shows the properties — settings kept across restarts — by name, each "
                       "with its number: what it is, then its name, type, value where it isn't "
                       "the default, and default. A property is a word that leaves its handle "
                       "for *pr@*, *pr!* and *pr-reset*; *man* shows what values it takes."),
              FF_TR_RU("Список свойств\n"
                       "Выводит свойства — настройки, которые помнятся после перезапуска, — "
                       "по имени, каждое со своим номером: что это, затем имя, тип, значение, "
                       "если оно не значение по умолчанию, и значение по умолчанию. Свойство — "
                       "слово, которое кладёт свой описатель для *pr@*, *pr!* и *pr-reset*; "
                       "*man* говорит, какие у него значения.")),
    FF_NATIVE("pr@", &moka::shell::property_words::pr_fetch,
              "( p -- x )" FF_SEE_ALSO("pr! pr-reset .pr") "  "
              FF_TR_EN("Fetch a property\n"
                       "Leaves the value of property *p*: a number, a real or a string, as the "
                       "property's type is, and for a `bool` property a flag, `true` or `false` — "
                       "*video.mode pr@*."),
              FF_TR_RU("Значение свойства\n"
                       "Кладёт значение свойства *p*: число, вещественное число или строку — по "
                       "типу свойства, а у свойства `bool` — флаг, `true` или `false`: "
                       "*video.mode pr@*.")),
    FF_NATIVE("pr!", &moka::shell::property_words::pr_store,
              "( x p -- )" FF_SEE_ALSO("pr@ pr-reset .pr") "  "
              FF_TR_EN("Set a property\n"
                       "Makes *x* the value of property *p* and saves it, so that it is kept "
                       "across restarts — *3 video.mode pr!*. A `bool` property takes a flag, "
                       "`true` or `false` — *true log.debug.enabled pr!*; any number but `0` is "
                       "true as well. It takes effect at once, unless *.pr* says the property "
                       "needs a restart."),
              FF_TR_RU("Задать свойство\n"
                       "Делает *x* значением свойства *p* и сохраняет его, так что оно помнится "
                       "после перезапуска: *3 video.mode pr!*. Свойству `bool` нужен флаг, `true` "
                       "или `false`: *true log.debug.enabled pr!*; истина и любое число, кроме "
                       "`0`. Оно действует сразу, если *.pr* не говорит, что свойству нужен "
                       "перезапуск.")),
    FF_NATIVE("pr-reset", &moka::shell::property_words::pr_reset,
              "( p -- )" FF_SEE_ALSO("pr@ pr! .pr") "  "
              FF_TR_EN("Reset a property\n"
                       "Gives property *p* its default value back and forgets the saved one — "
                       "*video.mode pr-reset*. To reset every property, hold K1 while the board "
                       "starts: press K2 with K1 held."),
              FF_TR_RU("Сбросить свойство\n"
                       "Возвращает свойству *p* значение по умолчанию и забывает сохранённое: "
                       "*video.mode pr-reset*. Чтобы сбросить все свойства, держите K1, пока "
                       "плата запускается: нажмите K2, не отпуская K1.")),
    FF_NATIVE(".langs", &moka::shell::property_words::dot_langs,
              "( -- )" FF_SEE_ALSO("language") "  "
              FF_TR_EN("List the languages\n"
                       "Lists the languages the shell can show its texts in, each with its code "
                       "and its name in that language; the current one is marked. *\"en\" "
                       "language pr!* switches to one."),
              FF_TR_RU("Список языков\n"
                       "Выводит языки, на которых оболочка может показывать свои тексты, — код "
                       "каждого и его название на нём самом; текущий отмечен. На язык "
                       "переключает *\"en\" language pr!*.")),
    FF_NATIVE_END,
};


// Открытые

/**
 * @brief Добавляет в словарь движка слова свойств и слово каждого свойства.
 *
 * Слово свойства — постоянная, которая кладёт описатель свойства, его адрес;
 * её справка — справка свойства. Контекст движка
 * (ff_platform_t::context) должен быть оболочкой moka::shell::forth.
 *
 * @param ff Движок.
 * @return @c FF_OK или ошибка ff_register() и ff_register_constant().
 */
ff_error_t moka::shell::property_words::register_words(ff_t *ff)
{
    ff_error_t err = ff_register(ff, WORDS);
    for (const moka::base_property *property = moka::base_property::first();
         property && err == FF_OK; property = property->next())
    {
        const std::intptr_t handle = reinterpret_cast<std::intptr_t>(property);
        err = ff_register_constant(ff, property->name(), handle, property->manual());
    }
    return err;
}


// Закрытые

/**
 * @brief Слово @c pr@ ( p -- x ): кладёт значение свойства.
 * @param ff Движок.
 */
void moka::shell::property_words::pr_fetch(ff_t *ff)
{
    const moka::base_property *const property = pop_property(ff);
    if (!property)
        return;

    const moka::property_variant value = property->variant();
    if (const bool *const flag = std::get_if<bool>(&value))
        ff_push_bool(ff, *flag);
    else if (const std::int64_t *const number = std::get_if<std::int64_t>(&value))
        ff_push_int(ff, *number);
    else if (const double *const real = std::get_if<double>(&value))
        ff_push_real(ff, *real);
    else if (const std::string *const text = std::get_if<std::string>(&value))
        ff_push_str(ff, text->data(), text->size());
}

/**
 * @brief Слово @c pr! ( x p -- ): задаёт значение свойства и сохраняет его.
 *
 * Под описателем со стека берётся значение того вида, что у свойства:
 * флаг, целое, вещественное число или строка. Флаг — любое число: 0 —
 * ложь, другое — истина (ff_pop_bool()).
 *
 * @param ff Движок.
 */
void moka::shell::property_words::pr_store(ff_t *ff)
{
    moka::base_property *const property = pop_property(ff);
    if (!property)
        return;

    moka::property_variant value = property->default_variant();
    if (std::holds_alternative<bool>(value))
    {
        bool flag = false;
        if (!ff_pop_bool(ff, &flag))
            return;
        value = flag;
    }
    else if (std::holds_alternative<std::int64_t>(value))
    {
        std::int64_t number = 0;
        if (!ff_pop_int(ff, &number))
            return;
        value = number;
    }
    else if (std::holds_alternative<double>(value))
    {
        double real = 0.0;
        if (!ff_pop_real(ff, &real))
            return;
        value = real;
    }
    else
    {
        const char *text = nullptr;
        if (!ff_pop_str(ff, &text))
            return;
        value = std::string{text};
    }

    const esp_err_t err = property->set_variant(value);
    if (err == ESP_ERR_INVALID_ARG)
    {
        ff_throwf(ff, moka::shell::p::INVALID_ARGUMENT,
                  FF_TR(ff, FF_TR_EN("Property '%s' can't be %s."),
                        FF_TR_RU("Свойство «%s» не может быть %s.")),
                  property->name(), format(value).c_str());
        return;
    }
    report_change(ff, *property, err);
}

/**
 * @brief Слово @c .pr ( -- ): выводит таблицу свойств.
 *
 * Таблица — как у ff (@c .s, @c man): libfort со скруглённой рамкой, но
 * без заголовка, в два столбца. В первом — номер свойства, во втором —
 * его название на языке оболочки, полужирным, а под ним сведения, по
 * строке на каждое: имя, тип, значение — только если оно не значение по
 * умолчанию — и значение по умолчанию. Что свойству нужен перезапуск,
 * сказано в названии. Название — своя строка таблицы, чтобы полужирным
 * его рисовала libfort и не сбивала ширину столбца; черты между ним и
 * сведениями нет. Подписи, как в сведениях о плате
 * (moka::app::hello()), дополнены точками до одной ширины — самой
 * длинной подписи языка оболочки, — так что значения стоят столбцом.
 * Свойства идут по имени — в таком порядке их держит список — и
 * разделены чертой. Так таблица узкая и помещается на экран в 64
 * знакоместа на любом языке. Таблица собирается и рисуется в PSRAM, как
 * и таблицы ff (moka::shell::forth::create_engine()); если памяти не
 * хватило, это ошибка −59, как у ff.
 *
 * @param ff Движок.
 */
void moka::shell::property_words::dot_pr(ff_t *ff)
{
    ft_set_u8strwid_func(&moka::shell::p::table_text_width);
    ft_table_t *const table = ft_create_table();
    if (!table)
    {
        ff_throwf(ff, moka::shell::p::ALLOCATE_ERROR,
                  FF_TR(ff, FF_TR_EN("Not enough memory for the table."),
                        FF_TR_RU("Не хватило памяти на таблицу.")));
        return;
    }
    ft_set_border_style(table, FT_SOLID_ROUND_STYLE);
    ft_set_cell_prop(table, FT_ANY_ROW, 0, FT_CPROP_TEXT_ALIGN, FT_ALIGNED_RIGHT);

    const char *const name_label = FF_TR(ff, FF_TR_EN("Name"), FF_TR_RU("Имя"));
    const char *const type_label = FF_TR(ff, FF_TR_EN("Type"), FF_TR_RU("Тип"));
    const char *const value_label = FF_TR(ff, FF_TR_EN("Value"), FF_TR_RU("Значение"));
    const char *const default_label = FF_TR(ff, FF_TR_EN("Default"), FF_TR_RU("По умолчанию"));
    // Ширина подписи с точками: самая длинная подпись, пробел и две точки.
    const int label_width =
        std::max({moka::vt::utf8::length(name_label), moka::vt::utf8::length(type_label),
                  moka::vt::utf8::length(value_label), moka::vt::utf8::length(default_label)})
        + 3;

    bool is_written = true;
    int number = 0;
    for (const moka::base_property *property = moka::base_property::first();
         property && is_written; property = property->next())
    {
        if (number > 0)
            is_written = ft_add_separator(table) == FT_SUCCESS;

        const moka::property_variant value = property->variant();
        const moka::property_variant default_value = property->default_variant();
        std::string title_text = title(ff, *property);
        if (property->requires_restart())
            title_text +=
                FF_TR(ff, FF_TR_EN(" (needs a restart)"), FF_TR_RU(" (нужен перезапуск)"));

        std::string details = labelled(name_label, label_width, property->name());
        details += labelled(type_label, label_width, property->type());
        if (value != default_value)
            details += labelled(value_label, label_width, format(value));
        details += labelled(default_label, label_width, format(default_value));
        details.pop_back(); // Перевод строки последней строки дал бы пустую строку.

        const std::string number_text = std::to_string(++number);
        const std::size_t title_row = ft_cur_row(table);
        is_written = is_written
                     && ft_set_cell_prop(table, title_row, 1, FT_CPROP_CONT_TEXT_STYLE,
                                         FT_TSTYLE_BOLD)
                            == FT_SUCCESS
                     && ft_u8write_ln(table, number_text.c_str(), title_text.c_str())
                            == FT_SUCCESS
                     && ft_u8write_ln(table, "", details.c_str()) == FT_SUCCESS;
    }

    // Таблицу libfort рисует в своём буфере; nullptr — его не дали.
    const char *const text =
        is_written ? static_cast<const char *>(ft_to_u8string(table)) : nullptr;
    if (text)
        shell(ff).write(text);
    else
        ff_throwf(ff, moka::shell::p::ALLOCATE_ERROR,
                  FF_TR(ff, FF_TR_EN("Not enough memory for the table."),
                        FF_TR_RU("Не хватило памяти на таблицу.")));
    ft_destroy_table(table);
}

/**
 * @brief Слово @c pr-reset ( p -- ): возвращает свойству значение по умолчанию.
 * @param ff Движок.
 */
void moka::shell::property_words::pr_reset(ff_t *ff)
{
    moka::base_property *const property = pop_property(ff);
    if (!property)
        return;

    report_change(ff, *property, property->reset());
}

/**
 * @brief Слово @c .langs ( -- ): выводит языки, на которых у ff есть тексты.
 *
 * Строка на язык: отметка @c * у текущего, код и название языка на нём
 * самом, — как выводило слово ff, которое из ff убрано: язык теперь задаёт
 * свойство @c language.
 *
 * @param ff Движок.
 */
void moka::shell::property_words::dot_langs(ff_t *ff)
{
    const std::string_view current{ff_lang(ff)};
    for (const char *const *lang = ff_tr_langs(); *lang; ++lang)
    {
        std::string line{current == *lang ? "* " : "  "};
        line += *lang;
        line += "  ";
        line += ff_tr_lang_name(*lang);
        line += '\n';
        shell(ff).write(line);
    }
}

/**
 * @brief Берёт со стека описатель свойства и находит свойство.
 *
 * Описатель — адрес свойства, его кладёт слово свойства. Число, которое
 * не адрес ни одного свойства, — ошибка −24, а не обращение по чужому
 * адресу.
 *
 * @param ff Движок.
 * @return Свойство; @c nullptr, если описателя на стеке нет или это не
 *         описатель, — тогда ошибка уже брошена.
 */
moka::base_property *moka::shell::property_words::pop_property(ff_t *ff)
{
    std::int64_t handle = 0;
    if (!ff_pop_int(ff, &handle))
        return nullptr;

    for (moka::base_property *property = moka::base_property::first(); property;
         property = property->next())
    {
        if (reinterpret_cast<std::intptr_t>(property) == handle)
            return property;
    }

    ff_throwf(ff, moka::shell::p::INVALID_ARGUMENT,
              FF_TR(ff, FF_TR_EN("%" PRId64 " is not a property; .pr lists them."),
                    FF_TR_RU("%" PRId64 " — не свойство; список свойств выводит .pr.")),
              handle);
    return nullptr;
}

/**
 * @brief Сообщает о новом значении свойства, если о нём есть что сказать.
 *
 * Значение, которое не удалось сохранить, действует только до перезапуска:
 * об этом оболочка предупреждает. О свойстве, которому нужен перезапуск,
 * она напоминает.
 *
 * @param ff Движок.
 * @param property Свойство, которое получило новое значение.
 * @param err Итог сохранения в NVS.
 */
void moka::shell::property_words::report_change(ff_t *ff, const moka::base_property &property,
                                                esp_err_t err)
{
    std::array<char, 160> message{};
    if (err != ESP_OK)
    {
        std::snprintf(message.data(), message.size(),
                      FF_TR(ff, FF_TR_EN("Property '%s' is not saved (%s): it lasts until a "
                                         "restart."),
                            FF_TR_RU("Свойство «%s» не сохранено (%s): оно действует до "
                                     "перезапуска.")),
                      property.name(), esp_err_to_name(err));
        shell(ff).report_warning(message.data());
    }
    else if (property.requires_restart())
    {
        std::snprintf(message.data(), message.size(),
                      FF_TR(ff, FF_TR_EN("Property '%s' takes effect after a restart.\n"),
                            FF_TR_RU("Свойство «%s» подействует после перезапуска.\n")),
                      property.name());
        shell(ff).write(message.data());
    }
}

/**
 * @brief Возвращает название свойства на языке оболочки.
 *
 * Название — первая строка справки после стековой нотации и слов
 * FF_SEE_ALSO(), за двумя пробелами, как у слов ff:
 * <tt>( -- p )  Видеорежим</tt>.
 *
 * @param ff Движок.
 * @param property Свойство.
 * @return Название, а если справка другого вида — вся её первая строка.
 */
std::string moka::shell::property_words::title(ff_t *ff, const moka::base_property &property)
{
    const char *const lang = ff_lang(ff);
    const std::size_t size = ff_tr_copy(lang, property.manual(), nullptr, 0);
    std::string text;
    text.resize(size);
    ff_tr_copy(lang, property.manual(), text.data(), size + 1);

    std::string_view line{text};
    line = line.substr(0, line.find('\n'));
    const std::size_t see = line.find(FF_SEE_SEP);
    const std::size_t gap = line.find("  ", see != std::string_view::npos ? see : 0);
    if (gap != std::string_view::npos)
    {
        line.remove_prefix(gap);
        line.remove_prefix(std::min(line.find_first_not_of(' '), line.size()));
    }
    return std::string{line};
}

/**
 * @brief Записывает значение свойства так, как его набирают в Форте.
 * @param value Значение.
 * @return Логическое значение — @c true или @c false, целое — как @c .,
 *         вещественное число — с шестью значащими цифрами, строка — в
 *         кавычках.
 */
std::string moka::shell::property_words::format(const moka::property_variant &value)
{
    if (const bool *const flag = std::get_if<bool>(&value))
        return *flag ? "true" : "false";

    if (const std::int64_t *const number = std::get_if<std::int64_t>(&value))
        return std::to_string(*number);

    if (const double *const real = std::get_if<double>(&value))
    {
        std::array<char, 32> text{};
        std::snprintf(text.data(), text.size(), "%g", *real);
        return text.data();
    }

    const std::string *const text = std::get_if<std::string>(&value);
    return '"' + *text + '"';
}

/**
 * @brief Строка сведений о свойстве: подпись, точки до общей ширины и
 *        значение, как в сведениях о плате (moka::app::hello()).
 *
 * Ширина — в знаках UTF-8: подписи на русском тоже встают столбцом.
 *
 * @param label Подпись.
 * @param width Ширина подписи с точками, знакоместа; точек — не меньше
 *        одной.
 * @param value Значение.
 * @return Строка с переводом строки: <tt>Имя ....... language</tt>.
 */
std::string moka::shell::property_words::labelled(std::string_view label, int width,
                                                  std::string_view value)
{
    const int dots = std::max(width - moka::vt::utf8::length(label) - 1, 1);
    std::string line{label};
    line += ' ';
    line.append(static_cast<std::size_t>(dots), '.');
    line += ' ';
    line += value;
    line += '\n';
    return line;
}

/**
 * @brief Возвращает оболочку — контекст движка.
 * @param ff Движок.
 * @return Оболочка.
 */
moka::shell::forth &moka::shell::property_words::shell(ff_t *ff)
{
    return *static_cast<moka::shell::forth *>(ff_context(ff));
}
