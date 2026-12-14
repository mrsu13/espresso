/**
 * @file moka_shell_log_words.h
 * @brief Объявление слов журнала moka::shell::log_words.
 */

/**
 * @file moka_shell_log_words.cpp
 * @brief Слова Форта для журнала: вывести, записать на SD-карту, стереть.
 */

#include "moka_shell_log_words.h"

#include "moka_log_journal.h"
#include "moka_shell_forth.h"

#include <esp_app_desc.h>

#include <array>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string_view>


namespace moka::shell::p
{

/** @brief Код исключения «ошибка ввода-вывода файла» по стандарту Forth. */
constexpr std::int64_t FILE_IO_ERROR = -37;

}


/**
 * @class moka::shell::log_words
 * @brief Слова Форта для журнала Moka (раздел 7.11 документа об
 *        устройстве).
 *
 * @c .log выводит журнал на экран, @c log-save пишет его текстом в файл на
 * SD-карте, @c log-clear стирает. Журнал — moka::log::journal; если
 * раздела журнала нет, слова говорят об этом исключением −37, ошибкой
 * ввода-вывода.
 */

const ff_native_word_t moka::shell::log_words::WORDS[] = {
    FF_NATIVE(".log", &moka::shell::log_words::dot_log,
              "( -- )" FF_SEE_ALSO("log-save log-clear log.debug.enabled .clock") "  "
              FF_TR_EN("Show the log\n"
                       "Shows the log of Moka kept in the flash, from the oldest record to the "
                       "newest: the date and time in *time.zone*, the level — `E`rror, "
                       "`W`arning, `I`nfo, `D`ebug — the tag of the module and the message. A "
                       "boot that never learned the time shows the time since the start: "
                       "`+00:01:12.345`. The log keeps about 1,300 short records and starts "
                       "anew with new firmware. *Ctrl+C* or K1 stops the output; the whole log "
                       "is easier to read in a file: *\"moka.log\" log-save*."),
              FF_TR_RU("Вывести журнал\n"
                       "Выводит журнал Moka из флеш-памяти от старых записей к новым: дату и "
                       "время в поясе *time.zone*, уровень — `E` ошибка, `W` предупреждение, "
                       "`I` сведения, `D` отладка, — метку модуля и сообщение. Запуск, в "
                       "котором время так и не стало известно, — со временем от запуска: "
                       "`+00:01:12.345`. Журнал держит около 1 300 коротких записей и с новой "
                       "прошивкой начинается заново. *Ctrl+C* или K1 прерывают вывод; весь "
                       "журнал удобнее читать в файле: *\"moka.log\" log-save*.")),
    FF_NATIVE("log-save", &moka::shell::log_words::log_save,
              "( path -- )" FF_SEE_ALSO(".log log-clear save") "  "
              FF_TR_EN("Save the log\n"
                       "Writes the log as text into the file *path* on the SD card, as *load* "
                       "opens files: the lines of *.log*, each with the source file and line "
                       "of the message, after a line with the firmware version and build. An "
                       "existing file is overwritten."),
              FF_TR_RU("Записать журнал\n"
                       "Пишет журнал текстом в файл *path* на SD-карте — путь как у *load*: "
                       "строки *.log*, у каждой ещё файл и строка исходного текста сообщения, "
                       "а первой — версия и сборка прошивки. Прежний файл заменяется.")),
    FF_NATIVE("log-clear", &moka::shell::log_words::log_clear,
              "( -- )" FF_SEE_ALSO(".log log-save") "  "
              FF_TR_EN("Clear the log\n"
                       "Erases the log in the flash. The times and record numbers of new "
                       "records go on from the erased ones. New firmware clears the log by "
                       "itself.")
              FF_TR_RU("Стереть журнал\n"
                       "Стирает журнал во флеш-памяти. Время и номера новых записей "
                       "продолжают стёртые. Новая прошивка стирает журнал сама.")),
    FF_NATIVE_END,
};


// Открытые

/**
 * @brief Добавляет слова журнала в словарь движка.
 *
 * Контекст движка (ff_platform_t::context) должен быть оболочкой
 * moka::shell::forth.
 *
 * @param ff Движок.
 * @return @c FF_OK или ошибка ff_register().
 */
ff_error_t moka::shell::log_words::register_words(ff_t *ff)
{
    return ff_register(ff, WORDS);
}


// Закрытые

/**
 * @brief Слово @c .log ( -- ): выводит журнал.
 *
 * Ctrl+C или K1 между строками прерывают вывод — исключение −28.
 *
 * @param ff Движок.
 */
void moka::shell::log_words::dot_log(ff_t *ff)
{
    if (!is_saved(ff))
        return;
    moka::shell::forth &forth = shell(ff);
    bool is_interrupted = false;
    int lines = 0;
    const bool is_whole = moka::log::journal::instance().print(
        [&](std::string_view line)
        {
            if (forth.is_interrupted())
            {
                is_interrupted = true;
                return false;
            }
            forth.write(line);
            forth.write("\n");
            ++lines;
            return true;
        },
        false);
    if (is_interrupted)
    {
        forth.throw_interrupt();
        return;
    }
    if (!is_whole)
        ff_throwf(ff, moka::shell::p::FILE_IO_ERROR, "%s",
                  FF_TR(ff, FF_TR_EN("Can't read the log."),
                        FF_TR_RU("Журнал не читается.")));
    else if (lines == 0)
        forth.write(FF_TR(ff, FF_TR_EN("The log is empty.\n"), FF_TR_RU("Журнал пуст.\n")));
}

/**
 * @brief Слово @c log-save ( path -- ): пишет журнал текстом в файл.
 * @param ff Движок.
 */
void moka::shell::log_words::log_save(ff_t *ff)
{
    const char *path = nullptr;
    if (!ff_pop_str(ff, &path) || !is_saved(ff))
        return;
    moka::shell::forth &forth = shell(ff);
    std::unique_ptr<std::FILE, decltype(&std::fclose)> file{forth.open_file(path, "w"),
                                                            &std::fclose};
    if (!file)
    {
        ff_throwf(ff, moka::shell::p::FILE_IO_ERROR,
                  FF_TR(ff, FF_TR_EN("Can't open %s: %s."),
                        FF_TR_RU("Не удалось открыть %s: %s.")),
                  path, std::strerror(errno));
        return;
    }

    const esp_app_desc_t *const app = esp_app_get_description();
    std::fprintf(file.get(), "Moka %s, build %02x%02x%02x%02x.\n", app->version,
                 app->app_elf_sha256[0], app->app_elf_sha256[1], app->app_elf_sha256[2],
                 app->app_elf_sha256[3]);
    int lines = 0;
    const bool is_whole = moka::log::journal::instance().print(
        [&file, &lines](std::string_view line)
        {
            std::fwrite(line.data(), 1, line.size(), file.get());
            std::fputc('\n', file.get());
            ++lines;
            return !std::ferror(file.get());
        },
        true);
    const bool is_written = !std::ferror(file.get());
    if (std::fclose(file.release()) != 0 || !is_written || !is_whole)
    {
        ff_throwf(ff, moka::shell::p::FILE_IO_ERROR,
                  FF_TR(ff, FF_TR_EN("Can't write %s: %s."),
                        FF_TR_RU("Не удалось записать %s: %s.")),
                  path, is_whole ? std::strerror(errno)
                                 : FF_TR(ff, FF_TR_EN("the log can't be read"),
                                         FF_TR_RU("журнал не читается")));
        return;
    }

    std::array<char, 160> text{};
    std::snprintf(text.data(), text.size(),
                  FF_TR(ff, FF_TR_EN("The log is in %s: %d records.\n"),
                        FF_TR_RU("Журнал записан в %s: записей — %d.\n")),
                  path, lines);
    forth.write(text.data());
}

/**
 * @brief Слово @c log-clear ( -- ): стирает журнал.
 * @param ff Движок.
 */
void moka::shell::log_words::log_clear(ff_t *ff)
{
    if (!is_saved(ff))
        return;
    if (!moka::log::journal::instance().clear())
    {
        ff_throwf(ff, moka::shell::p::FILE_IO_ERROR, "%s",
                  FF_TR(ff, FF_TR_EN("The log couldn't be erased."),
                        FF_TR_RU("Журнал не стёрся.")));
        return;
    }
    shell(ff).write(FF_TR(ff, FF_TR_EN("The log is erased.\n"), FF_TR_RU("Журнал стёрт.\n")));
}

/**
 * @brief Проверяет, сохраняется ли журнал.
 * @param ff Движок.
 * @return @c true, если раздел журнала есть; иначе исключение −37 уже
 *         брошено.
 */
bool moka::shell::log_words::is_saved(ff_t *ff)
{
    if (moka::log::journal::instance().is_saved())
        return true;
    ff_throwf(ff, moka::shell::p::FILE_IO_ERROR, "%s",
              FF_TR(ff,
                    FF_TR_EN("The log isn't saved: the board has no log partition. Flash Moka "
                             "over USB once."),
                    FF_TR_RU("Журнал не сохраняется: на плате нет раздела журнала. Прошейте "
                             "Moka по USB.")));
    return false;
}

/**
 * @brief Возвращает оболочку — контекст движка.
 * @param ff Движок.
 * @return Оболочка.
 */
moka::shell::forth &moka::shell::log_words::shell(ff_t *ff)
{
    return *static_cast<moka::shell::forth *>(ff_context(ff));
}
