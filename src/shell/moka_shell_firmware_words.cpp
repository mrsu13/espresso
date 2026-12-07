/**
 * @file moka_shell_firmware_words.h
 * @brief Объявление слов прошивки moka::shell::firmware_words.
 */

/**
 * @file moka_shell_firmware_words.cpp
 * @brief Слова Форта для прошивки: обновление с SD-карты и слоты прошивки.
 */

#include "moka_shell_firmware_words.h"

#include "moka_firmware_slot.h"
#include "moka_firmware_update.h"
#include "moka_shell_forth.h"
#include "moka_vt_style.h"
#include "moka_vt_utf8.h"

#include <esp_heap_caps.h>
#include <esp_system.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cinttypes>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <string_view>
#include <vector>


/**
 * @class moka::shell::firmware_words
 * @brief Слова Форта для прошивки (раздел 7.9 документа об устройстве).
 *
 * @c firmware-update пишет образ прошивки с SD-карты в свободный слот
 * флеш-памяти (moka::firmware::update), проверяет его вместе с подписью и
 * перезапускает плату в новую прошивку; @c .firmware выводит слоты
 * прошивки (moka::firmware::slot) — версию, сборку и состояние прошивки в
 * каждом.
 *
 * Слова работают через оболочку moka::shell::forth — контекст движка
 * (ff_context()): она открывает файлы, как для Форта, выводит текст и
 * замечает прерывание. Неудачное обновление — исключение −37, ошибка
 * ввода-вывода файла, с сообщением о том, что случилось; прерванное
 * (Ctrl+C, K1) — −28, прерывание пользователем.
 */


namespace moka::shell::p
{

/** @brief Код исключения «ошибка ввода-вывода файла» по стандарту Forth. */
constexpr std::int64_t FILE_IO_ERROR = -37;

/** @brief Код исключения «не удалось выделить память» по стандарту Forth (ALLOCATE). */
constexpr std::int64_t ALLOCATE_ERROR = -59;

/**
 * @brief Кусок образа, который @c firmware-update читает с карты и пишет во
 *        флеш-память за раз, байты.
 *
 * Буфер — во внутренней ОЗУ, пригодной для DMA: в него карта читает
 * образ без копирования, и из него ESP-IDF пишет во флеш-память кусками
 * до 8 КБ, а из PSRAM писала бы по 32 байта.
 */
constexpr std::size_t UPDATE_CHUNK = 4096;

/**
 * @brief Сколько @c firmware-update ждёт перед перезапуском, мс: за это
 *        время последняя строка доходит до экрана и до UART0.
 */
constexpr int RESTART_DELAY_MS = 500;

/** @brief Сколько шестнадцатеричных цифр в номере сборки (firmware_build()). */
constexpr int BUILD_DIGITS = 8;

/** @brief Промежуток между столбцами таблицы @c .firmware, знакоместа. */
constexpr int COLUMN_GAP = 2;

/**
 * @brief Возвращает номер сборки: начало контрольной суммы SHA-256
 *        программы — у каждой сборки своё.
 *
 * Версия у двух сборок одного коммита одна и та же, а номер сборки
 * разный.
 *
 * @param app Описание приложения.
 * @return @c BUILD_DIGITS шестнадцатеричных цифр.
 */
std::array<char, BUILD_DIGITS + 1> firmware_build(const esp_app_desc_t &app)
{
    std::array<char, BUILD_DIGITS + 1> text{};
    std::snprintf(text.data(), text.size(), "%02x%02x%02x%02x", app.app_elf_sha256[0],
                  app.app_elf_sha256[1], app.app_elf_sha256[2], app.app_elf_sha256[3]);
    return text;
}

/**
 * @brief Возвращает текстовое поле описания приложения для вывода.
 *
 * Поле может быть без нулевого байта, а в образе, который ещё не
 * проверен, — с любыми байтами: управляющие знаки заменяются на @c ?,
 * чтобы образ не мог управлять терминалом.
 *
 * @param field Поле: версия или имя проекта.
 * @return Текст поля.
 */
template<std::size_t SIZE>
std::string firmware_text(const char (&field)[SIZE])
{
    std::string text{field, ::strnlen(field, SIZE)};
    for (char &byte : text)
    {
        const auto code = static_cast<unsigned char>(byte);
        if (code < 0x20 || code == 0x7f)
            byte = '?';
    }
    return text;
}

/**
 * @brief Дописывает к строке таблицы ячейку: текст и пробелы до ширины
 *        столбца и промежутка за ним.
 * @param line Строка таблицы.
 * @param text Текст ячейки в UTF-8.
 * @param width Ширина столбца, знакоместа.
 */
void append_firmware_cell(std::string &line, std::string_view text, int width)
{
    line += text;
    const int padding = width - moka::vt::utf8::length(text) + COLUMN_GAP;
    line.append(static_cast<std::size_t>(std::max(padding, 0)), ' ');
}

/**
 * @brief Возвращает состояние слота словами — для @c .firmware.
 * @param ff Движок: язык текста.
 * @param state Состояние.
 * @return Текст на языке движка.
 */
const char *slot_state_text(ff_t *ff, moka::firmware::slot_state state)
{
    switch (state)
    {
    case moka::firmware::slot_state::running:
        return FF_TR(ff, FF_TR_EN("running"), FF_TR_RU("работает"));
    case moka::firmware::slot_state::next:
        return FF_TR(ff, FF_TR_EN("starts next"), FF_TR_RU("запустится"));
    case moka::firmware::slot_state::previous:
        return FF_TR(ff, FF_TR_EN("previous"), FF_TR_RU("прежняя"));
    case moka::firmware::slot_state::failed:
        return FF_TR(ff, FF_TR_EN("failed to start"), FF_TR_RU("не запустилась"));
    case moka::firmware::slot_state::invalid:
        return FF_TR(ff, FF_TR_EN("bad image"), FF_TR_RU("образ с ошибкой"));
    case moka::firmware::slot_state::empty:
        break;
    }
    return FF_TR(ff, FF_TR_EN("empty"), FF_TR_RU("пусто"));
}

}


const ff_native_word_t moka::shell::firmware_words::WORDS[] = {
    FF_NATIVE("firmware-update", &moka::shell::firmware_words::firmware_update,
              "( path -- )" FF_SEE_ALSO(".firmware save") "  "
              FF_TR_EN("Update the firmware\n"
                       "Writes the firmware image from file *path* — on the SD card, as for "
                       "*load* — into the slot of the flash the firmware doesn't run from, checks "
                       "the whole image with its signature and restarts the board into the new "
                       "firmware. Only an image signed with the same key as the running firmware "
                       "passes: the build signs `moka.bin` with the key `moka_signing_key.pem`.\n"
                       "\n"
                       "The new firmware runs on trial and confirms itself once the shell has "
                       "started. If it doesn't get that far, the next start — after a crash or "
                       "K2 — returns to the previous firmware. An update that fails or is "
                       "interrupted (*Ctrl+C* or K1) leaves the firmware as it was. Words not "
                       "saved by *save* are lost at the restart."),
              FF_TR_RU("Обновить прошивку\n"
                       "Пишет образ прошивки из файла *path* — на SD-карте, как у *load*, — в "
                       "слот флеш-памяти, из которого прошивка не работает, проверяет образ "
                       "целиком вместе с подписью и перезапускает плату в новую прошивку. "
                       "Проверку проходит только образ, подписанный тем же ключом, что и "
                       "работающая прошивка: сборка подписывает `moka.bin` ключом "
                       "`moka_signing_key.pem`.\n"
                       "\n"
                       "Новая прошивка работает «на пробу» и подтверждает себя, когда "
                       "запустилась оболочка. Если она до этого не дошла, следующий запуск — "
                       "после сбоя или кнопки K2 — вернёт прежнюю прошивку. Обновление, которое "
                       "не удалось или которое прервали (*Ctrl+C* или K1), оставляет прошивку "
                       "прежней. Слова, не сохранённые словом *save*, при перезапуске "
                       "пропадают.")),
    FF_NATIVE(".firmware", &moka::shell::firmware_words::dot_firmware,
              "( -- )" FF_SEE_ALSO("firmware-update") "  "
              FF_TR_EN("List the firmware slots\n"
                       "Shows the two slots of the flash for the firmware: it runs from one, and "
                       "*firmware-update* writes into the other, where the previous firmware "
                       "stays. For each slot — the version of its firmware, the build (the start "
                       "of the program's checksum, different for every build) and the state: "
                       "*running*; *starts next* — just written; *previous* — whole, the board "
                       "can return to it; *failed to start* — it ran on trial and didn't confirm "
                       "itself, so the board returned to the previous firmware; *bad image* — "
                       "incomplete, damaged or signed with another key; *empty*."),
              FF_TR_RU("Список слотов прошивки\n"
                       "Выводит два слота флеш-памяти для прошивки: из одного она работает, а в "
                       "другой пишет *firmware-update*, и в нём остаётся прежняя прошивка. Для "
                       "каждого слота — версия прошивки, сборка (начало контрольной суммы "
                       "программы, у каждой сборки своё) и состояние: *работает*; *запустится* — "
                       "её только что записали; *прежняя* — цела, и плата может к ней вернуться; "
                       "*не запустилась* — работала «на пробу» и не подтвердила себя, и плата "
                       "вернулась к прежней; *образ с ошибкой* — неполон, испорчен или подписан "
                       "другим ключом; *пусто*.")),
    FF_NATIVE_END,
};


// Открытые

/**
 * @brief Добавляет слова прошивки в словарь движка.
 *
 * Контекст движка (ff_platform_t::context) должен быть оболочкой
 * moka::shell::forth.
 *
 * @param ff Движок.
 * @return @c FF_OK или ошибка ff_register().
 */
ff_error_t moka::shell::firmware_words::register_words(ff_t *ff)
{
    return ff_register(ff, WORDS);
}


// Закрытые

/**
 * @brief Слово @c firmware-update ( path -- ): обновляет прошивку из файла.
 *
 * Файл открывается, как файлы Форта: относительный путь — от корня
 * SD-карты (moka::shell::forth::open_file()). По началу образа слово
 * говорит, что это за прошивка, — ещё до записи, — и отказывается от
 * файла, который не образ прошивки для этого чипа или больше слота. Затем
 * стирает в свободном слоте место под образ, пишет его кусками по
 * @c moka::shell::p::UPDATE_CHUNK, показывая, сколько записано, и
 * проверяет вместе с подписью (moka::firmware::update). Проверенный образ
 * становится загрузочным, и слово перезапускает плату. Между кусками
 * слово отдаёт процессор задаче простоя и замечает прерывание (Ctrl+C,
 * K1): тогда обновление отменяется, и прошивка остаётся прежней.
 *
 * @param ff Движок.
 */
void moka::shell::firmware_words::firmware_update(ff_t *ff)
{
    const char *path = nullptr;
    if (!ff_pop_str(ff, &path))
        return;
    moka::shell::forth &forth = shell(ff);

    std::unique_ptr<std::FILE, decltype(&std::fclose)> file{forth.open_file(path, "rb"),
                                                            &std::fclose};
    if (!file)
    {
        ff_throwf(ff, moka::shell::p::FILE_IO_ERROR,
                  FF_TR(ff, FF_TR_EN("Can't open %s: %s."),
                        FF_TR_RU("Не удалось открыть %s: %s.")),
                  path, std::strerror(errno));
        return;
    }
    // Без буфера библиотеки C куски образа идут с карты прямо в буфер
    // обновления.
    std::setvbuf(file.get(), nullptr, _IONBF, 0);
    long size = -1;
    if (std::fseek(file.get(), 0, SEEK_END) == 0)
        size = std::ftell(file.get());
    if (size < 0 || std::fseek(file.get(), 0, SEEK_SET) != 0)
    {
        ff_throwf(ff, moka::shell::p::FILE_IO_ERROR,
                  FF_TR(ff, FF_TR_EN("Can't read %s: %s."),
                        FF_TR_RU("Не удалось прочитать %s: %s.")),
                  path, std::strerror(errno));
        return;
    }

    moka::firmware::update update;
    const esp_partition_t *const partition = update.partition();
    if (!partition)
    {
        ff_throwf(ff, moka::shell::p::FILE_IO_ERROR,
                  FF_TR(ff,
                        FF_TR_EN("There is nowhere to write the firmware: the partition table "
                                 "has no slots for it."),
                        FF_TR_RU("Прошивку некуда записать: в таблице разделов нет слотов для "
                                 "неё.")));
        return;
    }
    if (static_cast<unsigned long>(size) > partition->size)
    {
        ff_throwf(ff, moka::shell::p::FILE_IO_ERROR,
                  FF_TR(ff, FF_TR_EN("%s is %ld bytes, more than the slot's %" PRIu32 "."),
                        FF_TR_RU("В %s %ld байт — больше, чем в слоте: %" PRIu32 ".")),
                  path, size, partition->size);
        return;
    }

    const std::unique_ptr<std::uint8_t, decltype(&heap_caps_free)> buffer{
        static_cast<std::uint8_t *>(
            heap_caps_malloc(moka::shell::p::UPDATE_CHUNK, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA)),
        &heap_caps_free};
    if (!buffer)
    {
        ff_throwf(ff, moka::shell::p::ALLOCATE_ERROR,
                  FF_TR(ff, FF_TR_EN("Not enough memory for the update: %zu bytes."),
                        FF_TR_RU("Не хватило памяти на обновление: %zu байт.")),
                  moka::shell::p::UPDATE_CHUNK);
        return;
    }

    // Первый кусок — начало образа: по нему видно, что это за прошивка,
    // ещё до того, как слот стёрт.
    std::size_t length = std::fread(buffer.get(), 1, moka::shell::p::UPDATE_CHUNK, file.get());
    if (std::ferror(file.get()))
    {
        ff_throwf(ff, moka::shell::p::FILE_IO_ERROR,
                  FF_TR(ff, FF_TR_EN("Can't read %s: %s."),
                        FF_TR_RU("Не удалось прочитать %s: %s.")),
                  path, std::strerror(errno));
        return;
    }
    esp_app_desc_t app{};
    const esp_err_t check = moka::firmware::update::describe({buffer.get(), length}, app);
    if (check != ESP_OK)
    {
        ff_throwf(ff, moka::shell::p::FILE_IO_ERROR, "%s",
                  check == ESP_ERR_NOT_SUPPORTED
                      ? FF_TR(ff, FF_TR_EN("The file is firmware for another chip."),
                              FF_TR_RU("В файле — прошивка для другого чипа."))
                      : FF_TR(ff, FF_TR_EN("The file is not a firmware image."),
                              FF_TR_RU("Файл — не образ прошивки.")));
        return;
    }

    std::array<char, 192> text{};
    std::snprintf(text.data(), text.size(),
                  FF_TR(ff, FF_TR_EN("Image: %s %s, build %s.\nErasing %s…\n"),
                        FF_TR_RU("Образ: %s %s, сборка %s.\nСтирание %s…\n")),
                  moka::shell::p::firmware_text(app.project_name).c_str(),
                  moka::shell::p::firmware_text(app.version).c_str(),
                  moka::shell::p::firmware_build(app).data(), partition->label);
    forth.write(text.data());

    esp_err_t error = update.begin(static_cast<std::size_t>(size));
    if (error != ESP_OK)
    {
        ff_throwf(ff, moka::shell::p::FILE_IO_ERROR,
                  FF_TR(ff, FF_TR_EN("Can't erase %s: %s."),
                        FF_TR_RU("Не удалось стереть %s: %s.")),
                  partition->label, esp_err_to_name(error));
        return;
    }

    int shown_percent = -1;
    while (length > 0)
    {
        error = update.write({buffer.get(), length});
        if (error != ESP_OK)
        {
            forth.write("\n");
            ff_throwf(ff, moka::shell::p::FILE_IO_ERROR,
                      FF_TR(ff, FF_TR_EN("Can't write to %s: %s."),
                            FF_TR_RU("Не удалось записать в %s: %s.")),
                      partition->label, esp_err_to_name(error));
            return;
        }
        // Сколько записано — в той же строке, пока число процентов растёт.
        const int percent =
            static_cast<int>(update.written() * 100 / static_cast<std::size_t>(size));
        if (percent != shown_percent)
        {
            shown_percent = percent;
            std::snprintf(text.data(), text.size(),
                          FF_TR(ff, FF_TR_EN("\rWriting to %s: %d%%"),
                                FF_TR_RU("\rЗапись в %s: %d %%")),
                          partition->label, percent);
            forth.write(text.data());
        }
        // Запись во флеш-память ждёт, не отдавая ядро: задача простоя
        // получает его здесь, иначе сработал бы сторожевой таймер задач.
        vTaskDelay(1);
        if (forth.is_interrupted())
        {
            forth.write("\n");
            forth.throw_interrupt();
            return;
        }
        length = std::fread(buffer.get(), 1, moka::shell::p::UPDATE_CHUNK, file.get());
    }
    forth.write("\n");
    if (std::ferror(file.get()))
    {
        ff_throwf(ff, moka::shell::p::FILE_IO_ERROR,
                  FF_TR(ff, FF_TR_EN("Can't read %s: %s."),
                        FF_TR_RU("Не удалось прочитать %s: %s.")),
                  path, std::strerror(errno));
        return;
    }

    forth.write(FF_TR(ff, FF_TR_EN("Checking the image and its signature…\n"),
                      FF_TR_RU("Проверка образа и подписи…\n")));
    error = update.finish();
    if (error == ESP_ERR_OTA_VALIDATE_FAILED)
    {
        ff_throwf(ff, moka::shell::p::FILE_IO_ERROR, "%s",
                  FF_TR(ff,
                        FF_TR_EN("The image failed the check: it is incomplete, damaged or "
                                 "signed with another key. The firmware stays as it was."),
                        FF_TR_RU("Образ не прошёл проверку: он неполон, испорчен или подписан "
                                 "другим ключом. Прошивка осталась прежней.")));
        return;
    }
    if (error != ESP_OK)
    {
        ff_throwf(ff, moka::shell::p::FILE_IO_ERROR,
                  FF_TR(ff, FF_TR_EN("Can't finish the update: %s."),
                        FF_TR_RU("Не удалось закончить обновление: %s.")),
                  esp_err_to_name(error));
        return;
    }

    forth.write(FF_TR(ff, FF_TR_EN("The image is whole and signed. Restarting…\n"),
                      FF_TR_RU("Образ цел и подписан. Перезапуск…\n")));
    file.reset();
    vTaskDelay(pdMS_TO_TICKS(moka::shell::p::RESTART_DELAY_MS));
    esp_restart();
}

/**
 * @brief Слово @c .firmware ( -- ): выводит слоты прошивки.
 *
 * Таблица — подписи столбцов полужирным и по строке на слот: имя слота,
 * версия прошивки, номер сборки и состояние (moka::firmware::slot::all()).
 * У пустого слота вместо версии и сборки — тире. Ширина столбцов — по
 * самому длинному тексту в них; таблица из двух слотов уже 64 знакомест.
 *
 * @param ff Движок.
 */
void moka::shell::firmware_words::dot_firmware(ff_t *ff)
{
    moka::shell::forth &forth = shell(ff);
    const std::vector<moka::firmware::slot> slots = moka::firmware::slot::all();

    const char *const slot_label = FF_TR(ff, FF_TR_EN("Slot"), FF_TR_RU("Слот"));
    const char *const version_label = FF_TR(ff, FF_TR_EN("Version"), FF_TR_RU("Версия"));
    const char *const build_label = FF_TR(ff, FF_TR_EN("Build"), FF_TR_RU("Сборка"));
    const char *const state_label = FF_TR(ff, FF_TR_EN("State"), FF_TR_RU("Состояние"));
    constexpr std::string_view NONE = "—";

    std::vector<std::string> versions;
    versions.reserve(slots.size());
    int slot_width = moka::vt::utf8::length(slot_label);
    int version_width = moka::vt::utf8::length(version_label);
    const int build_width =
        std::max(moka::vt::utf8::length(build_label), moka::shell::p::BUILD_DIGITS);
    for (const moka::firmware::slot &slot : slots)
    {
        versions.push_back(slot.state() == moka::firmware::slot_state::empty
                               ? std::string{NONE}
                               : moka::shell::p::firmware_text(slot.app().version));
        slot_width = std::max(slot_width, moka::vt::utf8::length(slot.label()));
        version_width = std::max(version_width, moka::vt::utf8::length(versions.back()));
    }

    std::string header;
    moka::shell::p::append_firmware_cell(header, slot_label, slot_width);
    moka::shell::p::append_firmware_cell(header, version_label, version_width);
    moka::shell::p::append_firmware_cell(header, build_label, build_width);
    header += state_label;
    std::array<char, moka::vt::style::SGR_SIZE> sgr{};
    const std::string_view restore = forth.terminal().current_style().sgr(sgr);
    forth.write("\x1b[1m");
    forth.write(header);
    forth.write(restore);
    forth.write("\n");

    for (std::size_t index = 0; index < slots.size(); ++index)
    {
        const moka::firmware::slot &slot = slots[index];
        const bool is_empty = slot.state() == moka::firmware::slot_state::empty;
        const std::array<char, moka::shell::p::BUILD_DIGITS + 1> build =
            moka::shell::p::firmware_build(slot.app());
        std::string line;
        moka::shell::p::append_firmware_cell(line, slot.label(), slot_width);
        moka::shell::p::append_firmware_cell(line, versions[index], version_width);
        moka::shell::p::append_firmware_cell(line, is_empty ? NONE : std::string_view{build.data()},
                                             build_width);
        line += moka::shell::p::slot_state_text(ff, slot.state());
        line += '\n';
        forth.write(line);
    }
}

/**
 * @brief Возвращает оболочку — контекст движка.
 * @param ff Движок.
 * @return Оболочка.
 */
moka::shell::forth &moka::shell::firmware_words::shell(ff_t *ff)
{
    return *static_cast<moka::shell::forth *>(ff_context(ff));
}
