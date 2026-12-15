/**
 * @file moka_shell_firmware_words.h
 * @brief Объявление слов прошивки moka::shell::firmware_words.
 */

/**
 * @file moka_shell_firmware_words.cpp
 * @brief Слова Форта для прошивки: обновление с SD-карты или по сети,
 *        проверка обновлений и слоты прошивки.
 */

#include "moka_shell_firmware_words.h"

#include "moka_firmware_slot.h"
#include "moka_shell_forth.h"
#include "moka_upgrade_board_versions.h"
#include "moka_upgrade_properties.h"
#include "moka_upgrade_service.h"
#include "moka_vt_style.h"
#include "moka_vt_utf8.h"
#include "moka_wifi_station.h"

#include <esp_system.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cerrno>
#include <cinttypes>
#include <cstdio>
#include <cstring>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>


/**
 * @class moka::shell::firmware_words
 * @brief Слова Форта для прошивки (раздел 7.9 документа об устройстве).
 *
 * @c firmware-update пишет образ прошивки — с SD-карты или по адресу HTTP
 * — в свободный слот флеш-памяти, проверяет его вместе с подписью и
 * перезапускает плату в новую прошивку; @c upgrade-check сразу проверяет,
 * нет ли по адресу свойства @c upgrade.url прошивки новее работающей, и,
 * если включено @c upgrade.auto.enabled, ставит её так же; @c .firmware
 * выводит слоты прошивки (moka::firmware::slot) — версию, сборку и
 * состояние прошивки в каждом. Ставит образ moka::firmware::installer, а
 * слова переводят его шаги в сообщения и полосу хода, а неудачи — в
 * исключения (install()). Файл и загрузка по сети
 * (moka::net::http_download) — только источники кусков образа.
 *
 * В свободный слот пишет одно обновление за раз: слова занимают его через
 * фоновую проверку обновлений moka::upgrade::service (lock_slot()), а о её
 * итогах оболочка сообщает перед приглашением (report_upgrade()).
 *
 * Слова работают через оболочку moka::shell::forth — контекст движка
 * (ff_context()): она открывает файлы, как для Форта, даёт станцию Wi-Fi и
 * службу обновлений, выводит текст и замечает прерывание. Неудачное
 * обновление — исключение −37, ошибка ввода-вывода, с сообщением о том,
 * что случилось; прерванное (Ctrl+C, K1) — −28, прерывание пользователем.
 */


namespace moka::shell::p
{

/** @brief Код исключения «ошибка ввода-вывода файла» по стандарту Forth. */
constexpr std::int64_t FILE_IO_ERROR = -37;

/** @brief Код исключения «не удалось выделить память» по стандарту Forth (ALLOCATE). */
constexpr std::int64_t ALLOCATE_ERROR = -59;

/**
 * @brief Сколько @c firmware-update ждёт перед перезапуском, мс: за это
 *        время последняя строка доходит до экрана и до UART0.
 */
constexpr int RESTART_DELAY_MS = 500;

/** @brief Сколько шестнадцатеричных цифр в номере сборки (firmware_build()). */
constexpr int BUILD_DIGITS = 8;

/** @brief Промежуток между столбцами таблицы @c .firmware, знакоместа. */
constexpr int COLUMN_GAP = 2;

/** @brief Самая широкая полоса хода записи, знакоместа. */
constexpr int PROGRESS_BAR_MAX = 40;

/** @brief Самая узкая полоса хода записи: если уже не помещается, её нет. */
constexpr int PROGRESS_BAR_MIN = 10;

/** @brief Знак записанной части полосы хода: полный блок. */
constexpr std::string_view PROGRESS_DONE = "█";

/** @brief Знак незаписанной части полосы хода: светлая штриховка. */
constexpr std::string_view PROGRESS_TODO = "░";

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
 * @brief Возвращает текстовое поле описания приложения как есть — для
 *        сравнения версий.
 * @param field Поле: версия или имя проекта; может быть без нулевого байта.
 * @return Текст поля.
 */
template<std::size_t SIZE>
std::string_view firmware_field(const char (&field)[SIZE])
{
    return std::string_view{field, ::strnlen(field, SIZE)};
}

/**
 * @brief Возвращает текстовое поле описания приложения для вывода.
 *
 * Поле может быть без нулевого байта, а в образе, который ещё не
 * проверен, — с любыми байтами: текст очищается
 * (moka::vt::utf8::printable()), чтобы образ не мог управлять терминалом.
 *
 * @param field Поле: версия или имя проекта.
 * @return Текст поля.
 */
template<std::size_t SIZE>
std::string firmware_text(const char (&field)[SIZE])
{
    return moka::vt::utf8::printable(moka::shell::p::firmware_field(field));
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
 * @brief Проверяет, начинается ли адрес с этой схемы, — без учёта регистра.
 * @param text Адрес или путь.
 * @param scheme Схема со знаками «://» — например, «http://».
 * @return @c true, если @p text начинается с @p scheme.
 */
bool has_scheme(std::string_view text, std::string_view scheme)
{
    return text.size() >= scheme.size()
        && std::equal(scheme.begin(), scheme.end(), text.begin(),
                      [](char left, char right)
                      {
                          return std::tolower(static_cast<unsigned char>(left))
                              == std::tolower(static_cast<unsigned char>(right));
                      });
}

/**
 * @brief Возвращает, почему не удалась загрузка, — словами, для сообщения.
 * @param ff Движок: язык текста.
 * @param error Ошибка moka::net::http_download::open().
 * @return Текст.
 */
const char *download_error_text(ff_t *ff, esp_err_t error)
{
    switch (error)
    {
    case ESP_ERR_HTTP_CONNECT:
        return FF_TR(ff, FF_TR_EN("no connection to the server"),
                     FF_TR_RU("нет соединения с сервером"));
    case ESP_ERR_TIMEOUT:
        return FF_TR(ff, FF_TR_EN("the server didn't answer"), FF_TR_RU("сервер не ответил"));
    case ESP_ERR_INVALID_ARG:
        return FF_TR(ff, FF_TR_EN("bad address"), FF_TR_RU("неверный адрес"));
    default:
        break;
    }
    return esp_err_to_name(error);
}

/**
 * @brief Возвращает, почему не удалось обновление в фоне, — словами, для
 *        сообщения перед приглашением.
 * @param ff Движок: язык текста.
 * @param event Событие @c failed фоновой проверки.
 * @return Текст.
 */
std::string upgrade_failure_text(ff_t *ff, const moka::upgrade::event &event)
{
    switch (event.result)
    {
    case moka::firmware::install_result::read_failed:
        return event.error == ESP_ERR_TIMEOUT
            ? FF_TR(ff, FF_TR_EN("no data for 10 s"), FF_TR_RU("10 с не было данных"))
            : FF_TR(ff, FF_TR_EN("the connection broke"), FF_TR_RU("соединение оборвалось"));
    case moka::firmware::install_result::short_image:
        return FF_TR(ff, FF_TR_EN("the image came incomplete"),
                     FF_TR_RU("образ пришёл не целиком"));
    case moka::firmware::install_result::check_failed:
        return FF_TR(ff,
                     FF_TR_EN("the image failed the check: it is incomplete, damaged or signed "
                              "with another key"),
                     FF_TR_RU("образ не прошёл проверку: он неполон, испорчен или подписан "
                              "другим ключом"));
    case moka::firmware::install_result::too_big:
        return FF_TR(ff, FF_TR_EN("the image is bigger than the slot"),
                     FF_TR_RU("образ больше слота"));
    case moka::firmware::install_result::no_memory:
        return FF_TR(ff, FF_TR_EN("not enough memory"), FF_TR_RU("не хватило памяти"));
    default:
        break;
    }
    return esp_err_to_name(event.error);
}

/**
 * @brief Возвращает строку хода записи: полосу и проценты, а если размер
 *        образа не известен — килобайты.
 *
 * Строка начинается с CR: каждая следующая рисуется поверх прежней. Полоса
 * — сколько поместится в строку терминала, но не шире
 * @c PROGRESS_BAR_MAX; последнее знакоместо остаётся пустым, чтобы
 * терминал не перенёс строку. Место под проценты — как под «100 %»: так
 * полоса не сдвигается. В шрифте платы нет долей знакоместа, поэтому
 * полоса растёт целыми знакоместами.
 *
 * @param ff Движок: язык текста.
 * @param label Имя слота.
 * @param written Сколько байтов записано.
 * @param size Размер образа, байты; -1 — не известен.
 * @param columns Ширина терминала, знакоместа.
 * @return Строка.
 */
std::string progress_line(ff_t *ff, const char *label, std::size_t written, long size, int columns)
{
    std::array<char, 64> text{};
    if (size <= 0)
    {
        std::snprintf(text.data(), text.size(),
                      FF_TR(ff, FF_TR_EN("\rWriting to %s: %zu KB"),
                            FF_TR_RU("\rЗапись в %s: %zu КБ")),
                      label, written / 1024);
        return text.data();
    }

    const char *const percent_format = FF_TR(ff, FF_TR_EN(" %d%%"), FF_TR_RU(" %d %%"));
    std::snprintf(text.data(), text.size(), FF_TR(ff, FF_TR_EN("Writing to %s:"),
                                                  FF_TR_RU("Запись в %s:")),
                  label);
    std::string line{"\r"};
    line += text.data();
    const int prefix_width = moka::vt::utf8::length(text.data());
    std::snprintf(text.data(), text.size(), percent_format, 100);
    const int percent_width = moka::vt::utf8::length(text.data());

    const int bar_width = std::min(moka::shell::p::PROGRESS_BAR_MAX,
                                   columns - 1 - prefix_width - 3 - percent_width);
    if (bar_width >= moka::shell::p::PROGRESS_BAR_MIN)
    {
        const std::size_t total = static_cast<std::size_t>(size);
        const int done = static_cast<int>(std::min(written, total) * bar_width / total);
        line += " [";
        for (int cell = 0; cell < bar_width; ++cell)
            line += cell < done ? moka::shell::p::PROGRESS_DONE : moka::shell::p::PROGRESS_TODO;
        line += ']';
    }
    std::snprintf(text.data(), text.size(), percent_format,
                  static_cast<int>(written * 100 / static_cast<std::size_t>(size)));
    line += text.data();
    return line;
}

/**
 * @brief Перезапускает плату в новую прошивку, дав последней строке дойти
 *        до экрана и UART0 (@c RESTART_DELAY_MS).
 */
[[noreturn]] void restart_board()
{
    vTaskDelay(pdMS_TO_TICKS(RESTART_DELAY_MS));
    esp_restart();
}

/**
 * @brief Отпускает свободный слот прошивки — для std::unique_ptr, который
 *        держит его, пока слово пишет в слот.
 * @param service Служба обновлений.
 */
void unlock_slot(moka::upgrade::service *service)
{
    service->unlock();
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
              "( path -- )" FF_SEE_ALSO(".firmware upgrade-check wifi-connect save") "  "
              FF_TR_EN("Update the firmware\n"
                       "Writes the firmware image from *path* — a file on the SD card, as for "
                       "*load*, or an `http://` address, for which the board must be on Wi-Fi "
                       "(*wifi-connect*) — into the slot of the flash the firmware doesn't run "
                       "from, showing a progress bar, checks the whole image with its signature "
                       "and restarts the board into the new firmware. Only an image signed with "
                       "the same key as the running firmware passes: the build signs `moka.bin` "
                       "with the key `moka_signing_key.pem`. A computer can serve it from the "
                       "build directory with `python3 -m http.server 8000`: "
                       "*\"http://192.168.1.10:8000/moka.bin\" firmware-update*. HTTPS isn't "
                       "needed: the signature proves the image. Any version is taken, an older "
                       "one too; *upgrade-check* takes only a newer one.\n"
                       "\n"
                       "The new firmware runs on trial and confirms itself once the shell has "
                       "started. If it doesn't get that far, the next start — after a crash or "
                       "K2 — returns to the previous firmware. An update that fails or is "
                       "interrupted (*Ctrl+C* or K1) leaves the firmware as it was. Words not "
                       "saved by *save* are lost at the restart."),
              FF_TR_RU("Обновить прошивку\n"
                       "Пишет образ прошивки из *path* — файла на SD-карте, как у *load*, или "
                       "адреса `http://`, для которого плата должна быть подключена к Wi-Fi "
                       "(*wifi-connect*), — в слот флеш-памяти, из которого прошивка не работает, "
                       "показывая полосу хода, проверяет образ целиком вместе с подписью и "
                       "перезапускает плату в новую прошивку. Проверку проходит только образ, "
                       "подписанный тем же ключом, что и работающая прошивка: сборка подписывает "
                       "`moka.bin` ключом `moka_signing_key.pem`. Компьютер может отдавать его "
                       "из каталога сборки командой `python3 -m http.server 8000`: "
                       "*\"http://192.168.1.10:8000/moka.bin\" firmware-update*. HTTPS не нужен: "
                       "подлинность образа доказывает подпись. Ставится любая версия, и старше "
                       "работающей тоже; *upgrade-check* ставит только новее.\n"
                       "\n"
                       "Новая прошивка работает «на пробу» и подтверждает себя, когда "
                       "запустилась оболочка. Если она до этого не дошла, следующий запуск — "
                       "после сбоя или кнопки K2 — вернёт прежнюю прошивку. Обновление, которое "
                       "не удалось или которое прервали (*Ctrl+C* или K1), оставляет прошивку "
                       "прежней. Слова, не сохранённые словом *save*, при перезапуске "
                       "пропадают.")),
    FF_NATIVE("upgrade-check", &moka::shell::firmware_words::upgrade_check,
              "( -- )" FF_SEE_ALSO("upgrade.url upgrade.auto.enabled firmware-update .firmware")
              "  "
              FF_TR_EN("Check for an upgrade\n"
                       "Checks at once whether *upgrade.url* has firmware newer than the running "
                       "one: reads the start of the image and compares the project and the "
                       "version number. If the image is newer and *upgrade.auto.enabled* is on, "
                       "writes it into the free slot with a progress bar, checks it with its "
                       "signature and restarts the board into it, as *firmware-update* does; "
                       "otherwise says what it found. Firmware that already failed to start on "
                       "this board isn't taken again. The board checks by itself too, every "
                       "*upgrade.check.interval* hours. Wi-Fi must be connected. Words not saved "
                       "by *save* are lost at the restart."),
              FF_TR_RU("Проверить обновление\n"
                       "Сразу проверяет, нет ли по адресу *upgrade.url* прошивки новее "
                       "работающей: читает начало образа и сравнивает проект и номер версии. "
                       "Если образ новее, а *upgrade.auto.enabled* включено, пишет его в "
                       "свободный слот, показывая полосу хода, проверяет вместе с подписью и "
                       "перезапускает плату в новую прошивку, как *firmware-update*; иначе "
                       "говорит, что нашла. Прошивку, которая уже не запустилась на этой плате, "
                       "второй раз не ставит. Плата проверяет и сама — раз в "
                       "*upgrade.check.interval* часов. Нужен подключённый Wi-Fi. Слова, не "
                       "сохранённые словом *save*, при перезапуске пропадают.")),
    FF_NATIVE(".firmware", &moka::shell::firmware_words::dot_firmware,
              "( -- )" FF_SEE_ALSO("firmware-update upgrade-check") "  "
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

/**
 * @brief Сообщает об итоге фоновой проверки обновлений, если о нём есть
 *        что сказать.
 *
 * Оболочка зовёт это перед приглашением (moka::shell::forth::run()): так
 * сообщение не сбивает набираемую строку. Сообщает о том, что есть новая
 * прошивка, если ставить её самой не задано, — с подсказкой, как её
 * поставить; что новая прошивка записана и запустится после перезапуска;
 * что поставить её не удалось.
 *
 * @param ff Движок.
 */
void moka::shell::firmware_words::report_upgrade(ff_t *ff)
{
    moka::shell::forth &forth = shell(ff);
    const std::optional<moka::upgrade::event> event = forth.upgrade().take_event();
    if (!event)
        return;

    // Версии очищены для вывода: байт, который не UTF-8, становится знаком
    // замены в три байта.
    const std::string version = moka::vt::utf8::printable(event->version);
    std::array<char, 384> text{};
    switch (event->type)
    {
    case moka::upgrade::event_type::available:
        std::snprintf(text.data(), text.size(),
                      FF_TR(ff,
                            FF_TR_EN("Firmware %s is available at upgrade.url; %s is running. To "
                                     "install it: upgrade.url pr@ firmware-update.\n"),
                            FF_TR_RU("По адресу upgrade.url есть прошивка %s, а работает %s. "
                                     "Поставить её: upgrade.url pr@ firmware-update.\n")),
                      version.c_str(),
                      moka::shell::p::firmware_text(esp_app_get_description()->version).c_str());
        break;
    case moka::upgrade::event_type::installed:
        std::snprintf(text.data(), text.size(),
                      FF_TR(ff,
                            FF_TR_EN("New firmware %s is downloaded and checked; it starts after "
                                     "a restart (K2).\n"),
                            FF_TR_RU("Новая прошивка %s загружена и проверена; она запустится "
                                     "после перезапуска (K2).\n")),
                      version.c_str());
        break;
    case moka::upgrade::event_type::failed:
        std::snprintf(text.data(), text.size(),
                      FF_TR(ff,
                            FF_TR_EN("Couldn't install new firmware %s: %s. The firmware stays "
                                     "as it was.\n"),
                            FF_TR_RU("Поставить новую прошивку %s не удалось: %s. Прошивка "
                                     "осталась прежней.\n")),
                      version.c_str(), moka::shell::p::upgrade_failure_text(ff, *event).c_str());
        break;
    }
    forth.write(text.data());
}


// Закрытые

/**
 * @brief Слово @c firmware-update ( path -- ): обновляет прошивку из файла
 *        или по адресу HTTP.
 *
 * Адрес, который начинается с @c http://, — загрузка по сети
 * (update_from_url()); @c https:// — ошибка: TLS в сборке нет, да и
 * подлинность образа проверяет подпись. Остальное — путь к файлу
 * (update_from_file()). Пока слово пишет, свободный слот занят: фоновая
 * проверка обновлений в него не пишет, а если пишет она — ошибка.
 *
 * @param ff Движок.
 */
void moka::shell::firmware_words::firmware_update(ff_t *ff)
{
    const char *source = nullptr;
    if (!ff_pop_str(ff, &source))
        return;
    if (moka::shell::p::has_scheme(source, "https://"))
    {
        ff_throwf(ff, moka::shell::p::FILE_IO_ERROR, "%s",
                  FF_TR(ff,
                        FF_TR_EN("HTTPS isn't supported, and isn't needed: the image's signature "
                                 "proves it. Use an http:// address."),
                        FF_TR_RU("HTTPS не поддерживается, да и не нужен: подлинность образа "
                                 "доказывает подпись. Нужен адрес http://.")));
        return;
    }
    if (!lock_slot(ff))
        return;
    const std::unique_ptr<moka::upgrade::service, decltype(&moka::shell::p::unlock_slot)> slot{
        &shell(ff).upgrade(), &moka::shell::p::unlock_slot};
    if (moka::shell::p::has_scheme(source, "http://"))
        update_from_url(ff, source);
    else
        update_from_file(ff, source);
}

/**
 * @brief Слово @c upgrade-check ( -- ): проверяет обновление по адресу
 *        @c upgrade.url и, если задано, ставит его.
 *
 * Слово читает начало образа и решает по нему
 * (moka::upgrade::board_versions::judge()), ставить ли прошивку: она должна
 * быть Moka с номером версии больше, чем у работающей, ещё не записанной
 * и не той, что уже не запустилась. Новую прошивку слово ставит, если
 * включено @c upgrade.auto.enabled, — в том же ответе сервера, с полосой
 * хода — и перезапускает плату; иначе говорит, что нашло, и подсказывает,
 * как поставить. Прошивка не Moka и версия, которую не разобрать, —
 * ошибка −37. Проверка из оболочки сдвигает следующую проверку по
 * расписанию (moka::upgrade::service::note_check()).
 *
 * @param ff Движок.
 */
void moka::shell::firmware_words::upgrade_check(ff_t *ff)
{
    moka::shell::forth &forth = shell(ff);
    const std::string url = moka::upgrade::properties::url.value();
    if (url.empty())
    {
        ff_throwf(ff, moka::shell::p::FILE_IO_ERROR, "%s",
                  FF_TR(ff,
                        FF_TR_EN("No upgrade address: set it with \"http://…/moka.bin\" "
                                 "upgrade.url pr!"),
                        FF_TR_RU("Адрес обновлений не задан: задайте его — \"http://…/moka.bin\" "
                                 "upgrade.url pr!")));
        return;
    }
    if (!is_wifi_connected(ff) || !lock_slot(ff))
        return;
    const std::unique_ptr<moka::upgrade::service, decltype(&moka::shell::p::unlock_slot)> slot{
        &forth.upgrade(), &moka::shell::p::unlock_slot};
    forth.upgrade().note_check();

    const std::string name = moka::vt::utf8::printable(url);
    std::string line{FF_TR(ff, FF_TR_EN("Checking "), FF_TR_RU("Проверка "))};
    line += name;
    line += "…\n";
    forth.write(line);
    moka::net::http_download download{url};
    if (!open_download(ff, download, name))
        return;

    const moka::upgrade::board_versions here = moka::upgrade::service::board();
    const bool is_auto = moka::upgrade::properties::auto_enabled.value();
    moka::upgrade::verdict verdict = moka::upgrade::verdict::not_newer;
    std::string project;
    moka::firmware::installer installer;
    installer.set_head_handler(
        [&](const esp_app_desc_t &app)
        {
            verdict = here.judge(moka::shell::p::firmware_field(app.project_name),
                                 moka::shell::p::firmware_field(app.version));
            project = moka::shell::p::firmware_text(app.project_name);
            std::array<char, 192> text{};
            std::snprintf(text.data(), text.size(),
                          FF_TR(ff, FF_TR_EN("There: %s %s, build %s; running: %s.\n"),
                                FF_TR_RU("На сервере: %s %s, сборка %s; работает %s.\n")),
                          project.c_str(), moka::shell::p::firmware_text(app.version).c_str(),
                          moka::shell::p::firmware_build(app).data(),
                          moka::vt::utf8::printable(here.running).c_str());
            forth.write(text.data());
            return verdict == moka::upgrade::verdict::newer && is_auto;
        });
    const moka::firmware::install_result result =
        install(ff, installer, name, static_cast<long>(download.size()),
                download_reader(ff, download));
    if (result == moka::firmware::install_result::done)
    {
        forth.write(FF_TR(ff, FF_TR_EN("The image is whole and signed. Restarting…\n"),
                          FF_TR_RU("Образ цел и подписан. Перезапуск…\n")));
        download.close();
        moka::shell::p::restart_board();
    }
    if (result != moka::firmware::install_result::declined)
        return;

    switch (verdict)
    {
    case moka::upgrade::verdict::newer:
        forth.write(FF_TR(ff,
                          FF_TR_EN("It is newer. To install it: upgrade.url pr@ firmware-update, "
                                   "or true upgrade.auto.enabled pr! and upgrade-check.\n"),
                          FF_TR_RU("Она новее. Поставить её: upgrade.url pr@ firmware-update — "
                                   "или true upgrade.auto.enabled pr! и upgrade-check.\n")));
        break;
    case moka::upgrade::verdict::not_newer:
        forth.write(FF_TR(ff, FF_TR_EN("Nothing newer than the running firmware.\n"),
                          FF_TR_RU("Новее работающей прошивки нет.\n")));
        break;
    case moka::upgrade::verdict::written:
        forth.write(FF_TR(ff,
                          FF_TR_EN("It is already written and starts after a restart (K2).\n"),
                          FF_TR_RU("Она уже записана и запустится после перезапуска (K2).\n")));
        break;
    case moka::upgrade::verdict::failed:
        forth.write(FF_TR(ff,
                          FF_TR_EN("This firmware already failed to start on the board; it "
                                   "isn't taken again.\n"),
                          FF_TR_RU("Эта прошивка уже не запустилась на плате; второй раз её не "
                                   "ставим.\n")));
        break;
    case moka::upgrade::verdict::other_project:
        ff_throwf(ff, moka::shell::p::FILE_IO_ERROR,
                  FF_TR(ff, FF_TR_EN("The image at upgrade.url isn't Moka: it is %s."),
                        FF_TR_RU("По адресу upgrade.url — не Moka, а %s.")),
                  project.c_str());
        break;
    case moka::upgrade::verdict::unknown_version:
        ff_throwf(ff, moka::shell::p::FILE_IO_ERROR, "%s",
                  FF_TR(ff,
                        FF_TR_EN("The versions can't be compared: one of them doesn't start "
                                 "with a number like 0.1.2."),
                        FF_TR_RU("Версии не сравнить: одна из них начинается не с номера вроде "
                                 "0.1.2.")));
        break;
    }
}

/**
 * @brief Обновляет прошивку из файла.
 *
 * Файл открывается, как файлы Форта: относительный путь — от корня
 * SD-карты (moka::shell::forth::open_file()). Размер файла известен
 * заранее, и место под образ стирается сразу (install()).
 *
 * @param ff Движок.
 * @param path Путь к файлу.
 */
void moka::shell::firmware_words::update_from_file(ff_t *ff, const char *path)
{
    std::unique_ptr<std::FILE, decltype(&std::fclose)> file{shell(ff).open_file(path, "rb"),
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

    const moka::firmware::installer::reader_fn read =
        [&file](std::span<std::uint8_t> data, std::string &error) -> long
    {
        const std::size_t count = std::fread(data.data(), 1, data.size(), file.get());
        if (count < data.size() && std::ferror(file.get()))
        {
            error = std::strerror(errno);
            return -1;
        }
        return static_cast<long>(count);
    };
    moka::firmware::installer installer;
    installer.set_head_handler(
        [ff](const esp_app_desc_t &app)
        {
            describe_image(ff, app);
            return true;
        });
    if (install(ff, installer, path, size, read) != moka::firmware::install_result::done)
        return;
    shell(ff).write(FF_TR(ff, FF_TR_EN("The image is whole and signed. Restarting…\n"),
                          FF_TR_RU("Образ цел и подписан. Перезапуск…\n")));
    file.reset();
    moka::shell::p::restart_board();
}

/**
 * @brief Обновляет прошивку по адресу HTTP.
 *
 * Нужен Wi-Fi: без подключения — ошибка. Образ загружается
 * (moka::net::http_download) и сразу пишется во флеш-память: целиком в
 * памяти он не держится. Если сервер сказал размер, место под образ
 * стирается сразу и полоса хода показывает, сколько процентов записано;
 * если нет — стирается по ходу записи и видно, сколько килобайтов.
 *
 * @param ff Движок.
 * @param url Адрес: @c http://сервер[:порт]/путь.
 */
void moka::shell::firmware_words::update_from_url(ff_t *ff, const char *url)
{
    if (!is_wifi_connected(ff))
        return;
    moka::shell::forth &forth = shell(ff);
    const std::string name = moka::vt::utf8::printable(url);
    std::string line{FF_TR(ff, FF_TR_EN("Downloading "), FF_TR_RU("Загрузка "))};
    line += name;
    line += "…\n";
    forth.write(line);

    moka::net::http_download download{url};
    if (!open_download(ff, download, name))
        return;
    moka::firmware::installer installer;
    installer.set_head_handler(
        [ff](const esp_app_desc_t &app)
        {
            describe_image(ff, app);
            return true;
        });
    if (install(ff, installer, name, static_cast<long>(download.size()),
                download_reader(ff, download))
        != moka::firmware::install_result::done)
        return;
    forth.write(FF_TR(ff, FF_TR_EN("The image is whole and signed. Restarting…\n"),
                      FF_TR_RU("Образ цел и подписан. Перезапуск…\n")));
    download.close();
    moka::shell::p::restart_board();
}

/**
 * @brief Проверяет, подключён ли Wi-Fi, — для загрузки по сети.
 * @param ff Движок.
 * @return @c true, если подключён; иначе исключение −37 уже брошено.
 */
bool moka::shell::firmware_words::is_wifi_connected(ff_t *ff)
{
    if (shell(ff).wifi().status().state == moka::wifi::station_state::connected)
        return true;
    ff_throwf(ff, moka::shell::p::FILE_IO_ERROR, "%s",
              FF_TR(ff, FF_TR_EN("Wi-Fi isn't connected: connect with wifi-connect first."),
                    FF_TR_RU("Wi-Fi не подключён: сначала подключитесь словом "
                             "wifi-connect.")));
    return false;
}

/**
 * @brief Занимает свободный слот прошивки для слова.
 *
 * Если в слот пишет фоновая проверка обновлений, — ошибка −37 с тем,
 * сколько она записала. Отпускает слот moka::upgrade::service::unlock().
 *
 * @param ff Движок.
 * @return @c true, если слот занят словом; иначе исключение уже брошено.
 */
bool moka::shell::firmware_words::lock_slot(ff_t *ff)
{
    moka::upgrade::service &service = shell(ff).upgrade();
    if (service.try_lock())
        return true;
    const int progress = service.progress();
    if (progress >= 0)
        ff_throwf(ff, moka::shell::p::FILE_IO_ERROR,
                  FF_TR(ff,
                        FF_TR_EN("The board is installing an upgrade by itself: %d%% written. "
                                 "Wait until it ends."),
                        FF_TR_RU("Плата сама ставит обновление: записано %d %%. Дождитесь "
                                 "конца.")),
                  progress);
    else
        ff_throwf(ff, moka::shell::p::FILE_IO_ERROR, "%s",
                  FF_TR(ff,
                        FF_TR_EN("The board is checking for an upgrade by itself. Try again in "
                                 "a moment."),
                        FF_TR_RU("Плата сама проверяет обновления. Повторите чуть позже.")));
    return false;
}

/**
 * @brief Соединяется с сервером и читает заголовки ответа.
 *
 * Ответ сервера с другим кодом, чем 200, — ошибка с этим кодом;
 * перенаправления не выполняются.
 *
 * @param ff Движок.
 * @param download Загрузка.
 * @param name Адрес для сообщений, очищенный.
 * @return @c true, если тело ответа можно читать; иначе исключение −37 уже
 *         брошено.
 */
bool moka::shell::firmware_words::open_download(ff_t *ff, moka::net::http_download &download,
                                                std::string_view name)
{
    const std::string text{name};
    const esp_err_t error = download.open();
    if (error == ESP_ERR_INVALID_RESPONSE)
    {
        ff_throwf(ff, moka::shell::p::FILE_IO_ERROR,
                  FF_TR(ff, FF_TR_EN("Can't download %s: the server answered %d."),
                        FF_TR_RU("Не удалось загрузить %s: сервер ответил %d.")),
                  text.c_str(), download.status());
        return false;
    }
    if (error != ESP_OK)
    {
        ff_throwf(ff, moka::shell::p::FILE_IO_ERROR,
                  FF_TR(ff, FF_TR_EN("Can't download %s: %s."),
                        FF_TR_RU("Не удалось загрузить %s: %s.")),
                  text.c_str(), moka::shell::p::download_error_text(ff, error));
        return false;
    }
    return true;
}

/**
 * @brief Возвращает источник образа — тело ответа сервера.
 *
 * Кусок кончился раньше, чем пришло всё тело ответа, — обрыв; так видно
 * обрыв и у ответа без размера.
 *
 * @param ff Движок: язык текстов ошибок.
 * @param download Открытая загрузка; должна жить, пока источник читают.
 * @return Источник для moka::firmware::installer::run().
 */
moka::firmware::installer::reader_fn moka::shell::firmware_words::download_reader(
    ff_t *ff, moka::net::http_download &download)
{
    return [ff, &download](std::span<std::uint8_t> data, std::string &error_text) -> long
    {
        const int count = download.read(data);
        if (count > 0)
            return count;
        if (count == 0 && (download.size() >= 0 || download.is_complete()))
            return 0;
        error_text = count == -ESP_ERR_HTTP_EAGAIN
            ? FF_TR(ff, FF_TR_EN("no data for 10 s"), FF_TR_RU("10 с не было данных"))
            : FF_TR(ff, FF_TR_EN("the connection broke"), FF_TR_RU("соединение оборвалось"));
        return -1;
    };
}

/**
 * @brief Говорит, что за прошивка в образе, — по его началу, до записи.
 * @param ff Движок.
 * @param app Описание приложения из начала образа.
 */
void moka::shell::firmware_words::describe_image(ff_t *ff, const esp_app_desc_t &app)
{
    std::array<char, 192> text{};
    std::snprintf(text.data(), text.size(),
                  FF_TR(ff, FF_TR_EN("Image: %s %s, build %s.\n"),
                        FF_TR_RU("Образ: %s %s, сборка %s.\n")),
                  moka::shell::p::firmware_text(app.project_name).c_str(),
                  moka::shell::p::firmware_text(app.version).c_str(),
                  moka::shell::p::firmware_build(app).data());
    shell(ff).write(text.data());
}

/**
 * @brief Ставит образ и переводит шаги установки в сообщения, а неудачу —
 *        в исключение.
 *
 * Начало образа решает обработчик, которого задал вызывающий. Затем слово
 * говорит, что стирает слот, рисует полосу хода записи в одной строке
 * (progress_line()) и говорит, что проверяет образ. Ctrl+C или K1 между
 * кусками отменяют установку — исключение −28; другая неудача — −37 с
 * сообщением о том, что случилось. Прошивка при этом остаётся прежней.
 * Перезапускает плату тот, кто вызвал, — закрыв источник.
 *
 * @param ff Движок.
 * @param installer Установка с обработчиком начала образа.
 * @param source Откуда образ — для сообщений: путь или адрес.
 * @param size Размер образа, байты; -1 — не известен.
 * @param read Читает образ кусками.
 * @return @c done — образ записан, проверен и станет загрузочным;
 *         @c declined — его отклонил обработчик начала, исключения нет;
 *         иначе исключение уже брошено.
 */
moka::firmware::install_result moka::shell::firmware_words::install(
    ff_t *ff, moka::firmware::installer &installer, std::string_view source, long size,
    const moka::firmware::installer::reader_fn &read)
{
    moka::shell::forth &forth = shell(ff);
    const std::string name{source};
    const int columns = forth.terminal().columns();
    std::string shown_progress;
    installer.set_stage_handler(
        [&](moka::firmware::install_stage stage)
        {
            if (stage == moka::firmware::install_stage::erasing)
            {
                std::array<char, 64> text{};
                std::snprintf(text.data(), text.size(),
                              FF_TR(ff, FF_TR_EN("Erasing %s…\n"), FF_TR_RU("Стирание %s…\n")),
                              installer.partition()->label);
                forth.write(text.data());
            }
            else if (stage == moka::firmware::install_stage::checking)
            {
                if (!shown_progress.empty())
                    forth.write("\n");
                shown_progress.clear();
                forth.write(FF_TR(ff, FF_TR_EN("Checking the image and its signature…\n"),
                                  FF_TR_RU("Проверка образа и подписи…\n")));
            }
        });
    // Строка хода рисуется заново, только когда она изменилась.
    installer.set_progress_handler(
        [&](std::size_t written, long image_size)
        {
            std::string line = moka::shell::p::progress_line(ff, installer.partition()->label,
                                                             written, image_size, columns);
            if (line == shown_progress)
                return;
            forth.write(line);
            shown_progress = std::move(line);
        });
    installer.set_cancel_check([&forth] { return forth.is_interrupted(); });

    const moka::firmware::install_result result = installer.run(size, read);
    if (!shown_progress.empty())
        forth.write("\n");

    const esp_partition_t *const partition = installer.partition();
    switch (result)
    {
    case moka::firmware::install_result::done:
    case moka::firmware::install_result::declined:
        break;
    case moka::firmware::install_result::no_slot:
        ff_throwf(ff, moka::shell::p::FILE_IO_ERROR,
                  FF_TR(ff,
                        FF_TR_EN("There is nowhere to write the firmware: the partition table "
                                 "has no slots for it."),
                        FF_TR_RU("Прошивку некуда записать: в таблице разделов нет слотов для "
                                 "неё.")));
        break;
    case moka::firmware::install_result::too_big:
        ff_throwf(ff, moka::shell::p::FILE_IO_ERROR,
                  FF_TR(ff, FF_TR_EN("%s is %ld bytes, more than the slot's %" PRIu32 "."),
                        FF_TR_RU("В %s %ld байт — больше, чем в слоте: %" PRIu32 ".")),
                  name.c_str(), size, partition->size);
        break;
    case moka::firmware::install_result::no_memory:
        ff_throwf(ff, moka::shell::p::ALLOCATE_ERROR,
                  FF_TR(ff, FF_TR_EN("Not enough memory for the update: %zu bytes."),
                        FF_TR_RU("Не хватило памяти на обновление: %zu байт.")),
                  moka::firmware::installer::CHUNK_SIZE);
        break;
    case moka::firmware::install_result::read_failed:
        ff_throwf(ff, moka::shell::p::FILE_IO_ERROR,
                  FF_TR(ff, FF_TR_EN("Can't read %s: %s."),
                        FF_TR_RU("Не удалось прочитать %s: %s.")),
                  name.c_str(), installer.error_text().c_str());
        break;
    case moka::firmware::install_result::not_image:
        ff_throwf(ff, moka::shell::p::FILE_IO_ERROR, "%s",
                  FF_TR(ff, FF_TR_EN("This is not a firmware image."),
                        FF_TR_RU("Это не образ прошивки.")));
        break;
    case moka::firmware::install_result::other_chip:
        ff_throwf(ff, moka::shell::p::FILE_IO_ERROR, "%s",
                  FF_TR(ff, FF_TR_EN("The image is firmware for another chip."),
                        FF_TR_RU("Образ — прошивка для другого чипа.")));
        break;
    case moka::firmware::install_result::erase_failed:
        ff_throwf(ff, moka::shell::p::FILE_IO_ERROR,
                  FF_TR(ff, FF_TR_EN("Can't erase %s: %s."),
                        FF_TR_RU("Не удалось стереть %s: %s.")),
                  partition->label, esp_err_to_name(installer.error()));
        break;
    case moka::firmware::install_result::write_failed:
        ff_throwf(ff, moka::shell::p::FILE_IO_ERROR,
                  FF_TR(ff, FF_TR_EN("Can't write to %s: %s."),
                        FF_TR_RU("Не удалось записать в %s: %s.")),
                  partition->label, esp_err_to_name(installer.error()));
        break;
    case moka::firmware::install_result::short_image:
        ff_throwf(ff, moka::shell::p::FILE_IO_ERROR,
                  FF_TR(ff, FF_TR_EN("%s ended after %zu bytes of %ld."),
                        FF_TR_RU("%s кончился на %zu байтах из %ld.")),
                  name.c_str(), installer.written(), size);
        break;
    case moka::firmware::install_result::check_failed:
        ff_throwf(ff, moka::shell::p::FILE_IO_ERROR, "%s",
                  FF_TR(ff,
                        FF_TR_EN("The image failed the check: it is incomplete, damaged or "
                                 "signed with another key. The firmware stays as it was."),
                        FF_TR_RU("Образ не прошёл проверку: он неполон, испорчен или подписан "
                                 "другим ключом. Прошивка осталась прежней.")));
        break;
    case moka::firmware::install_result::finish_failed:
        ff_throwf(ff, moka::shell::p::FILE_IO_ERROR,
                  FF_TR(ff, FF_TR_EN("Can't finish the update: %s."),
                        FF_TR_RU("Не удалось закончить обновление: %s.")),
                  esp_err_to_name(installer.error()));
        break;
    case moka::firmware::install_result::cancelled:
        forth.throw_interrupt();
        break;
    }
    return result;
}

/**
 * @brief Слово @c .firmware ( -- ): выводит слоты прошивки.
 *
 * Таблица — подписи столбцов полужирным и по строке на слот: имя слота,
 * версия прошивки, номер сборки и состояние (moka::firmware::slot::all()).
 * У пустого слота вместо версии и сборки — тире. Ширина столбцов — по
 * самому длинному тексту в них; таблица из двух слотов уже 64 знакомест.
 * Если в свободный слот как раз пишет фоновая проверка обновлений, под
 * таблицей сказано, сколько она записала: образ в слоте пока неполон.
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

    const int progress = forth.upgrade().progress();
    if (progress >= 0)
    {
        std::array<char, 96> text{};
        std::snprintf(text.data(), text.size(),
                      FF_TR(ff, FF_TR_EN("The board is installing an upgrade: %d%% written.\n"),
                            FF_TR_RU("Плата ставит обновление: записано %d %%.\n")),
                      progress);
        forth.write(text.data());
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
