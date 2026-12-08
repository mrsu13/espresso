/**
 * @file moka_shell_firmware_words.h
 * @brief Объявление слов прошивки moka::shell::firmware_words.
 */

/**
 * @file moka_shell_firmware_words.cpp
 * @brief Слова Форта для прошивки: обновление с SD-карты или по сети и слоты прошивки.
 */

#include "moka_shell_firmware_words.h"

#include "moka_firmware_slot.h"
#include "moka_firmware_update.h"
#include "moka_net_http_download.h"
#include "moka_shell_forth.h"
#include "moka_vt_style.h"
#include "moka_vt_utf8.h"
#include "moka_wifi_station.h"

#include <esp_heap_caps.h>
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
#include <string>
#include <string_view>
#include <vector>


/**
 * @class moka::shell::firmware_words
 * @brief Слова Форта для прошивки (раздел 7.9 документа об устройстве).
 *
 * @c firmware-update пишет образ прошивки — с SD-карты или по адресу HTTP
 * — в свободный слот флеш-памяти (moka::firmware::update), проверяет его
 * вместе с подписью и перезапускает плату в новую прошивку; @c .firmware
 * выводит слоты прошивки (moka::firmware::slot) — версию, сборку и
 * состояние прошивки в каждом. Файл и загрузка по сети
 * (moka::net::http_download) — только источники кусков образа
 * (image_reader): записывает и проверяет образ одно и то же install().
 *
 * Слова работают через оболочку moka::shell::forth — контекст движка
 * (ff_context()): она открывает файлы, как для Форта, даёт станцию Wi-Fi,
 * выводит текст и замечает прерывание. Неудачное обновление — исключение
 * −37, ошибка ввода-вывода, с сообщением о том, что случилось; прерванное
 * (Ctrl+C, K1) — −28, прерывание пользователем.
 */


namespace moka::shell::p
{

/** @brief Код исключения «ошибка ввода-вывода файла» по стандарту Forth. */
constexpr std::int64_t FILE_IO_ERROR = -37;

/** @brief Код исключения «не удалось выделить память» по стандарту Forth (ALLOCATE). */
constexpr std::int64_t ALLOCATE_ERROR = -59;

/**
 * @brief Кусок образа, который @c firmware-update читает с карты или из
 *        сети и пишет во флеш-память за раз, байты.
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
 * проверен, — с любыми байтами: текст очищается
 * (moka::vt::utf8::printable()), чтобы образ не мог управлять терминалом.
 *
 * @param field Поле: версия или имя проекта.
 * @return Текст поля.
 */
template<std::size_t SIZE>
std::string firmware_text(const char (&field)[SIZE])
{
    return moka::vt::utf8::printable(std::string_view{field, ::strnlen(field, SIZE)});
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
 * @brief Перезапускает плату в новую прошивку, дав последней строке дойти
 *        до экрана и UART0 (@c RESTART_DELAY_MS).
 */
[[noreturn]] void restart_board()
{
    vTaskDelay(pdMS_TO_TICKS(RESTART_DELAY_MS));
    esp_restart();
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
              "( path -- )" FF_SEE_ALSO(".firmware wifi-connect save") "  "
              FF_TR_EN("Update the firmware\n"
                       "Writes the firmware image from *path* — a file on the SD card, as for "
                       "*load*, or an `http://` address, for which the board must be on Wi-Fi "
                       "(*wifi-connect*) — into the slot of the flash the firmware doesn't run "
                       "from, checks the whole image with its signature and restarts the board "
                       "into the new firmware. Only an image signed with the same key as the "
                       "running firmware passes: the build signs `moka.bin` with the key "
                       "`moka_signing_key.pem`. A computer can serve it from the build directory "
                       "with `python3 -m http.server 8000`: *\"http://192.168.1.10:8000/moka.bin\" "
                       "firmware-update*. HTTPS isn't needed: the signature proves the image.\n"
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
                       "проверяет образ целиком вместе с подписью и перезапускает плату в новую "
                       "прошивку. Проверку проходит только образ, подписанный тем же ключом, что "
                       "и работающая прошивка: сборка подписывает `moka.bin` ключом "
                       "`moka_signing_key.pem`. Компьютер может отдавать его из каталога сборки "
                       "командой `python3 -m http.server 8000`: "
                       "*\"http://192.168.1.10:8000/moka.bin\" firmware-update*. HTTPS не нужен: "
                       "подлинность образа доказывает подпись.\n"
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
 * @brief Слово @c firmware-update ( path -- ): обновляет прошивку из файла
 *        или по адресу HTTP.
 *
 * Адрес, который начинается с @c http://, — загрузка по сети
 * (update_from_url()); @c https:// — ошибка: TLS в сборке нет, да и
 * подлинность образа проверяет подпись. Остальное — путь к файлу
 * (update_from_file()).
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
    if (moka::shell::p::has_scheme(source, "http://"))
        update_from_url(ff, source);
    else
        update_from_file(ff, source);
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

    const image_reader read = [&file](std::span<std::uint8_t> data, std::string &error) -> long
    {
        const std::size_t count = std::fread(data.data(), 1, data.size(), file.get());
        if (count < data.size() && std::ferror(file.get()))
        {
            error = std::strerror(errno);
            return -1;
        }
        return static_cast<long>(count);
    };
    if (!install(ff, path, size, read))
        return;
    file.reset();
    moka::shell::p::restart_board();
}

/**
 * @brief Обновляет прошивку по адресу HTTP.
 *
 * Нужен Wi-Fi: без подключения — ошибка. Образ загружается
 * (moka::net::http_download) и сразу пишется во флеш-память: целиком в
 * памяти он не держится. Если сервер сказал размер, место под образ
 * стирается сразу и видно, сколько процентов записано; если нет — стирается
 * по ходу записи и видно, сколько килобайтов. Ответ сервера с другим
 * кодом, чем 200, — ошибка с этим кодом; перенаправления не выполняются.
 *
 * @param ff Движок.
 * @param url Адрес: @c http://сервер[:порт]/путь.
 */
void moka::shell::firmware_words::update_from_url(ff_t *ff, const char *url)
{
    moka::shell::forth &forth = shell(ff);
    if (forth.wifi().status().state != moka::wifi::station_state::connected)
    {
        ff_throwf(ff, moka::shell::p::FILE_IO_ERROR, "%s",
                  FF_TR(ff, FF_TR_EN("Wi-Fi isn't connected: connect with wifi-connect first."),
                        FF_TR_RU("Wi-Fi не подключён: сначала подключитесь словом "
                                 "wifi-connect.")));
        return;
    }
    const std::string name = moka::vt::utf8::printable(url);
    std::string line{FF_TR(ff, FF_TR_EN("Downloading "), FF_TR_RU("Загрузка "))};
    line += name;
    line += "…\n";
    forth.write(line);

    moka::net::http_download download{url};
    const esp_err_t error = download.open();
    if (error == ESP_ERR_INVALID_RESPONSE)
    {
        ff_throwf(ff, moka::shell::p::FILE_IO_ERROR,
                  FF_TR(ff, FF_TR_EN("Can't download %s: the server answered %d."),
                        FF_TR_RU("Не удалось загрузить %s: сервер ответил %d.")),
                  name.c_str(), download.status());
        return;
    }
    if (error != ESP_OK)
    {
        ff_throwf(ff, moka::shell::p::FILE_IO_ERROR,
                  FF_TR(ff, FF_TR_EN("Can't download %s: %s."),
                        FF_TR_RU("Не удалось загрузить %s: %s.")),
                  name.c_str(), moka::shell::p::download_error_text(ff, error));
        return;
    }

    // Кусок кончился раньше, чем пришло всё тело ответа, — обрыв; так
    // видно обрыв и у ответа без размера.
    const image_reader read = [ff, &download](std::span<std::uint8_t> data,
                                              std::string &error_text) -> long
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
    if (!install(ff, name, static_cast<long>(download.size()), read))
        return;
    download.close();
    moka::shell::p::restart_board();
}

/**
 * @brief Пишет образ в свободный слот, проверяет его и делает загрузочным.
 *
 * По началу образа говорит, что это за прошивка, — ещё до записи, — и
 * отказывается от образа, который не образ прошивки для этого чипа или
 * больше слота. Затем стирает в свободном слоте место под образ — сразу,
 * если размер известен, или по ходу записи, — пишет образ кусками по
 * @c moka::shell::p::UPDATE_CHUNK, показывая в одной строке, сколько
 * записано, и проверяет вместе с подписью (moka::firmware::update). Между
 * кусками отдаёт процессор задаче простоя и замечает прерывание (Ctrl+C,
 * K1): тогда обновление отменяется, и прошивка остаётся прежней. О любой
 * неудаче бросает исключение с сообщением; перезапускает плату тот, кто
 * вызвал, — закрыв источник.
 *
 * @param ff Движок.
 * @param source Откуда образ — для сообщений: путь или адрес.
 * @param size Размер образа, байты; -1 — не известен.
 * @param read Читает образ кусками.
 * @return @c true, если образ записан, проверен и станет загрузочным;
 *         @c false — исключение уже брошено.
 */
bool moka::shell::firmware_words::install(ff_t *ff, std::string_view source, long size,
                                          const image_reader &read)
{
    moka::shell::forth &forth = shell(ff);
    const std::string name{source};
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
        return false;
    }
    if (size >= 0 && static_cast<unsigned long>(size) > partition->size)
    {
        ff_throwf(ff, moka::shell::p::FILE_IO_ERROR,
                  FF_TR(ff, FF_TR_EN("%s is %ld bytes, more than the slot's %" PRIu32 "."),
                        FF_TR_RU("В %s %ld байт — больше, чем в слоте: %" PRIu32 ".")),
                  name.c_str(), size, partition->size);
        return false;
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
        return false;
    }
    const std::span<std::uint8_t> chunk{buffer.get(), moka::shell::p::UPDATE_CHUNK};

    // Первый кусок — начало образа: по нему видно, что это за прошивка,
    // ещё до того, как слот стёрт.
    std::string error_text;
    long length = fill(read, chunk, error_text);
    if (length < 0)
    {
        ff_throwf(ff, moka::shell::p::FILE_IO_ERROR,
                  FF_TR(ff, FF_TR_EN("Can't read %s: %s."),
                        FF_TR_RU("Не удалось прочитать %s: %s.")),
                  name.c_str(), error_text.c_str());
        return false;
    }
    esp_app_desc_t app{};
    const esp_err_t check =
        moka::firmware::update::describe(chunk.first(static_cast<std::size_t>(length)), app);
    if (check != ESP_OK)
    {
        ff_throwf(ff, moka::shell::p::FILE_IO_ERROR, "%s",
                  check == ESP_ERR_NOT_SUPPORTED
                      ? FF_TR(ff, FF_TR_EN("The image is firmware for another chip."),
                              FF_TR_RU("Образ — прошивка для другого чипа."))
                      : FF_TR(ff, FF_TR_EN("This is not a firmware image."),
                              FF_TR_RU("Это не образ прошивки.")));
        return false;
    }

    std::array<char, 192> text{};
    std::snprintf(text.data(), text.size(),
                  FF_TR(ff, FF_TR_EN("Image: %s %s, build %s.\n"),
                        FF_TR_RU("Образ: %s %s, сборка %s.\n")),
                  moka::shell::p::firmware_text(app.project_name).c_str(),
                  moka::shell::p::firmware_text(app.version).c_str(),
                  moka::shell::p::firmware_build(app).data());
    forth.write(text.data());
    const bool is_size_known = size >= 0;
    if (is_size_known)
    {
        std::snprintf(text.data(), text.size(),
                      FF_TR(ff, FF_TR_EN("Erasing %s…\n"), FF_TR_RU("Стирание %s…\n")),
                      partition->label);
        forth.write(text.data());
    }

    esp_err_t error = update.begin(is_size_known ? static_cast<std::size_t>(size) : 0);
    if (error != ESP_OK)
    {
        ff_throwf(ff, moka::shell::p::FILE_IO_ERROR,
                  FF_TR(ff, FF_TR_EN("Can't erase %s: %s."),
                        FF_TR_RU("Не удалось стереть %s: %s.")),
                  partition->label, esp_err_to_name(error));
        return false;
    }

    long shown_progress = -1;
    while (length > 0)
    {
        error = update.write(chunk.first(static_cast<std::size_t>(length)));
        if (error != ESP_OK)
        {
            forth.write("\n");
            ff_throwf(ff, moka::shell::p::FILE_IO_ERROR,
                      FF_TR(ff, FF_TR_EN("Can't write to %s: %s."),
                            FF_TR_RU("Не удалось записать в %s: %s.")),
                      partition->label, esp_err_to_name(error));
            return false;
        }
        // Сколько записано — в той же строке, пока число растёт: проценты
        // или, если размер не известен, килобайты.
        const long progress = is_size_known
            ? static_cast<long>(update.written() * 100 / static_cast<std::size_t>(size))
            : static_cast<long>(update.written() / 1024);
        if (progress != shown_progress)
        {
            shown_progress = progress;
            std::snprintf(text.data(), text.size(),
                          is_size_known ? FF_TR(ff, FF_TR_EN("\rWriting to %s: %ld%%"),
                                                FF_TR_RU("\rЗапись в %s: %ld %%"))
                                        : FF_TR(ff, FF_TR_EN("\rWriting to %s: %ld KB"),
                                                FF_TR_RU("\rЗапись в %s: %ld КБ")),
                          partition->label, progress);
            forth.write(text.data());
        }
        // Запись во флеш-память ждёт, не отдавая ядро: задача простоя
        // получает его здесь, иначе сработал бы сторожевой таймер задач.
        vTaskDelay(1);
        if (forth.is_interrupted())
        {
            forth.write("\n");
            forth.throw_interrupt();
            return false;
        }
        length = fill(read, chunk, error_text);
        if (length < 0)
        {
            forth.write("\n");
            ff_throwf(ff, moka::shell::p::FILE_IO_ERROR,
                      FF_TR(ff, FF_TR_EN("Can't read %s: %s."),
                            FF_TR_RU("Не удалось прочитать %s: %s.")),
                      name.c_str(), error_text.c_str());
            return false;
        }
    }
    forth.write("\n");
    if (is_size_known && update.written() != static_cast<std::size_t>(size))
    {
        ff_throwf(ff, moka::shell::p::FILE_IO_ERROR,
                  FF_TR(ff, FF_TR_EN("%s ended after %zu bytes of %ld."),
                        FF_TR_RU("%s кончился на %zu байтах из %ld.")),
                  name.c_str(), update.written(), size);
        return false;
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
        return false;
    }
    if (error != ESP_OK)
    {
        ff_throwf(ff, moka::shell::p::FILE_IO_ERROR,
                  FF_TR(ff, FF_TR_EN("Can't finish the update: %s."),
                        FF_TR_RU("Не удалось закончить обновление: %s.")),
                  esp_err_to_name(error));
        return false;
    }

    forth.write(FF_TR(ff, FF_TR_EN("The image is whole and signed. Restarting…\n"),
                      FF_TR_RU("Образ цел и подписан. Перезапуск…\n")));
    return true;
}

/**
 * @brief Наполняет кусок образа: читает, пока кусок не полон или образ не
 *        кончился.
 *
 * Из сети данные приходят кусками любого размера, а describe() нужно
 * начало образа целиком: так каждый кусок, кроме последнего, полон.
 *
 * @param read Читает образ.
 * @param chunk Кусок.
 * @param error Текст ошибки, если чтение не удалось.
 * @return Сколько байтов в куске; 0 — образ кончился; -1 — ошибка.
 */
long moka::shell::firmware_words::fill(const image_reader &read, std::span<std::uint8_t> chunk,
                                       std::string &error)
{
    std::size_t filled = 0;
    while (filled < chunk.size())
    {
        const long count = read(chunk.subspan(filled), error);
        if (count < 0)
            return -1;
        if (count == 0)
            break;
        filled += static_cast<std::size_t>(count);
    }
    return static_cast<long>(filled);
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
