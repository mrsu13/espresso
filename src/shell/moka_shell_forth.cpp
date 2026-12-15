/**
 * @file moka_shell_forth.h
 * @brief Объявление оболочки Форта moka::shell::forth.
 */

/**
 * @file moka_shell_forth.cpp
 * @brief Оболочка Форта: движок ff на терминале, редактор строки и история строк.
 */

#include "moka_shell_forth.h"

#include "moka_board_test.h"
#include "moka_core_usage.h"
#include "moka_editor_config.h"
#include "moka_editor_editor.h"
#include "moka_editor_messages.h"
#include "moka_editor_position.h"
#include "moka_editor_theme.h"
#include "moka_firmware_slot.h"
#include "moka_log.h"
#include "moka_shell_clock_words.h"
#include "moka_shell_firmware_words.h"
#include "moka_shell_labelled.h"
#include "moka_shell_log_words.h"
#include "moka_shell_properties.h"
#include "moka_shell_property_words.h"
#include "moka_shell_terminal_words.h"
#include "moka_shell_wifi_words.h"
#include "moka_vt_controls.h"
#include "moka_vt_display.h"
#include "moka_vt_input_event.h"
#include "moka_vt_key_event.h"
#include "moka_vt_mouse_event.h"
#include "moka_vt_utf8.h"

#include <ff/src/3rdparty/fort/fort.h>

#include <esp_heap_caps.h>
#include <esp_timer.h>
#include <sys/stat.h>

#include <algorithm>
#include <cassert>
#include <cerrno>
#include <cstddef>
#include <cstring>
#include <initializer_list>
#include <new>
#include <optional>
#include <string>
#include <variant>


/**
 * @class moka::shell::forth
 * @brief Оболочка Форта: движок ff на терминале (раздел 7 документа об устройстве).
 *
 * Работает в своей задаче. Создаёт движок ff, выводит подсказку и
 * повторяет: приглашение ff, строка из редактора строки, выполнение
 * строки ff_eval(). Приглашение показывает, что определение или
 * комментарий ещё не закрыты: «>» — обычное, «:>» — внутри определения,
 * «(>» — внутри комментария; так определение пишется в несколько строк.
 * Знак «>» — вместо ▶ приглашения ff: шрифты терминалов ПК часто рисуют ▶
 * эмодзи шириной в два знакоместа.
 * Приглашение всегда начинается с начала строки экрана: если вывод
 * кончился не переводом строки, оболочка его добавляет.
 *
 * Вывод Форта идёт в терминал, предупреждения ff — ярко-жёлтым. При
 * ошибке оболочка ставит знак @c ^ под словом, на котором она случилась,
 * и выводит сообщение ff красным (mark_error()). Выполненные строки
 * попадают в историю строк и в файл истории на SD-карте. Временные строки
 * ff оболочка освобождает после каждой строки, набранной вне определения,
 * если стек пуст (раздел 7.3).
 *
 * Ctrl+C и короткое нажатие K1 прерывают выполняющийся код Форта
 * (interrupt(), раздел 7.6): ff останавливается на ближайшем переходе или
 * вызове слова, а слова терминала, которые ждут, замечают прерывание не
 * позже чем через @c moka::shell::p::WAIT_STEP_MS. Клавиши, нажатые, пока
 * код выполнялся, терминал при этом сбрасывает, как терминал Unix. О
 * прерывании оболочка сообщает ярко-жёлтым. Пока код не выполняется,
 * Ctrl+C — обычная клавиша: редактор строки по ней отменяет строку.
 *
 * Долгий код Форта раз в @c moka::shell::p::YIELD_PERIOD_US отдаёт
 * процессор, чтобы не сработал сторожевой таймер задач (раздел 5.3).
 * Относительные пути файлов Форта отсчитываются от корня SD-карты. Память
 * слов и строк Форта ограничена @c moka::shell::p::MEMORY_LIMIT.
 *
 * Слова терминала (раздел 7.5) добавляет в словарь ff
 * moka::shell::terminal_words; им оболочка даёт терминал, вывод, чтение
 * строки (@c accept), смену видеорежима, проверку платы и сохранение
 * словаря (@c save). Слово @c accept набирает строку своим редактором
 * строки со своей историей, начиная с места курсора — после вопроса,
 * который вывела программа.
 *
 * Словарь, сохранённый словом @c save, — файл @c moka.ff на SD-карте —
 * оболочка загружает при запуске (раздел 7.7).
 *
 * Слова прошивки — обновление с SD-карты и слоты прошивки — добавляет
 * moka::shell::firmware_words; файл обновления оболочка открывает так же,
 * как файлы Форта (open_file()). Запустившись, оболочка подтверждает
 * новую прошивку, которую загрузчик запустил «на пробу» после обновления
 * (раздел 7.9).
 *
 * Слово @c edit открывает полноэкранный редактор (edit(), раздел 8),
 * когда строка, в которой оно было, выполнится: тогда никакое слово не
 * выполняется, и пересборка правленого слова может забыть и создать
 * заново любые слова после него. Подсветке синтаксиса в редакторе
 * оболочка — словарь (find()), а её вид выбирает по видеорежиму.
 *
 * Строку оболочки подсвечивает moka::shell::line_highlighter — тем же
 * видом и со словарём ff (раздел 7.4). Подсветку редактор строки
 * обновляет, когда клавиши не приходят @c moka::shell::p::HIGHLIGHT_DELAY_MS:
 * вставленный в терминал ПК текст она не задерживает. Строки
 * незаконченного определения или комментария оболочка отдаёт подсветке,
 * а когда ff ждёт новую строку вне определения, — забывает.
 */


namespace
{

/** @brief Метка журнала файла: её берут макросы MOKA_LOGE … MOKA_LOGD (moka_log.h). */
constexpr const char *MOKA_LOG_TAG = "shell";

}


namespace moka::shell::p
{

/**
 * @brief Размер стека задачи оболочки, байты.
 *
 * Внутренний интерпретатор ff, вложенные @c evaluate и @c load, а ещё
 * проверка платы и файл истории работают на этом стеке. По замеру
 * больше всего занимают 16 вложенных @c evaluate — 4,1 КБ; остальное —
 * запас для полноэкранного редактора и @c save (раздел 10 документа
 * об устройстве).
 */
constexpr int TASK_STACK = 16384;

/** @brief Приоритет задачи оболочки — ниже, чем у задач ввода. */
constexpr int TASK_PRIORITY = 3;

/**
 * @brief Предел памяти слов и строк Форта (ff_platform_t::mem_limit), байты.
 *
 * Сверх него ff даёт ошибку −8, а не отнимает память у экрана и задач.
 * Эта память Форта есть в любом видеорежиме: буфер кадра оставляет
 * свободным то, что Форт ещё не занял (heap_reserve()). Замер на плате:
 * при 64 КБ куча кончилась бы раньше предела.
 */
constexpr std::size_t MEMORY_LIMIT = 32 * 1024;

/**
 * @brief Сколько байтов кучи сверх памяти Форта остаётся свободным при смене
 *        видеорежима.
 *
 * Запас для всего, что берёт память потом: на время вывода @c .s и
 * @c man библиотека таблиц ff берёт в куче до 17 КБ, файлы на SD-карте,
 * вывод длинного текста (print()).
 */
constexpr std::size_t SYSTEM_RESERVE = 20 * 1024;

/** @brief Как часто долгий код Форта отдаёт процессор задачам простоя, мкс. */
constexpr std::int64_t YIELD_PERIOD_US = 100000;

/** @brief Период опроса проверки платы, мс. */
constexpr int POLL_PERIOD_MS = 10;

/**
 * @brief Шаг ожидания слов, которые ждут ввода или времени, мс.
 *
 * Между шагами слово проверяет, не прервано ли выполнение: прерывание
 * доходит до него не позже чем через шаг.
 */
constexpr int WAIT_STEP_MS = 50;

/**
 * @brief Сколько клавиши должны не приходить, чтобы редактор строки обновил подсветку, мс.
 *
 * Текст, вставленный в терминал ПК, приходит по байту за 87 мкс, и
 * подсветка его не задерживает: разбор строки на каждую клавишу
 * отставал бы от UART0, и очередь ввода переполнялась бы. Набирают
 * медленнее, и подсветка успевает после каждой клавиши (раздел 7.4).
 */
constexpr int HIGHLIGHT_DELAY_MS = 20;

/**
 * @brief Куча, из которой берёт @c malloc: внутренняя ОЗУ.
 *
 * У PSRAM тоже есть @c MALLOC_CAP_DEFAULT — память из неё дают и по нему,
 * — а @c malloc её не трогает (CONFIG_SPIRAM_USE_CAPS_ALLOC). Поэтому
 * сводка памяти и проверки перед большими выделениями спрашивают кучу
 * так же, как её спрашивает @c malloc.
 */
constexpr std::uint32_t MALLOC_CAPS = MALLOC_CAP_DEFAULT | MALLOC_CAP_INTERNAL;

/** @brief Код исключения «прерывание пользователем» по стандарту Forth: Ctrl+C или K1. */
constexpr std::int64_t USER_INTERRUPT = -28;

/** @brief Код исключения «ошибка ввода-вывода файла» по стандарту Forth. */
constexpr std::int64_t FILE_IO_ERROR = -37;

/** @brief Сколько байтов строк помнит история слова @c accept. */
constexpr int INPUT_HISTORY_BYTES = 1024;

/** @brief Сколько строк помнит история слова @c accept. */
constexpr int INPUT_HISTORY_LINES = 32;

/**
 * @brief Вид приглашения — полужирный ярко-жёлтый.
 *
 * Полужирное приглашение видно и в 2-цветных видеорежимах, где
 * ярко-жёлтого нет.
 */
constexpr std::string_view PROMPT_STYLE = "\x1b[1;93m";

/** @brief Знак, которым кончается приглашение ff (ff_prompt()): ▶. */
constexpr std::string_view FF_PROMPT_MARK = "▶";

/**
 * @brief Знак приглашения оболочки — «>» вместо ▶ ff.
 *
 * Шрифты терминалов ПК часто рисуют ▶ эмодзи в два знакоместа, и строка
 * после приглашения сдвигается; «>» — знак ASCII: он есть в любом шрифте
 * и занимает одно знакоместо.
 */
constexpr std::string_view PROMPT_MARK = ">";

/** @brief Цвет предупреждений ff — ярко-жёлтый: он есть во всех палитрах. */
constexpr std::string_view WARNING_COLOUR = "\x1b[93m";

/** @brief Цвет ошибок — красный: он есть и в 4-цветной палитре. */
constexpr std::string_view ERROR_COLOUR = "\x1b[31m";


/** @brief Файл словаря на SD-карте: его пишет @c save, а оболочка загружает при запуске. */
constexpr std::string_view WORDS_FILE = "moka.ff";

/** @brief Новый файл словаря: @c save пишет его и, записав целиком, ставит на место прежнего. */
constexpr std::string_view NEW_WORDS_FILE = "moka.new";

/** @brief Прежний файл словаря: им становится @c WORDS_FILE, когда @c save записал новый. */
constexpr std::string_view OLD_WORDS_FILE = "moka.bak";

/**
 * @brief Сколько кучи должно быть свободно, чтобы открыть полноэкранный редактор, байты.
 *
 * Текст, история правок, буфер обмена и строки экрана редактора вместе
 * занимают до 25 КБ, обычно — несколько килобайт; без памяти на них
 * программа остановилась бы, поэтому редактор открывается, только если
 * столько свободно.
 */
constexpr std::size_t EDITOR_HEAP = 16 * 1024;

/** @brief Сколько вывода Форта во время пересборки собирается для сообщения редактора, байты. */
constexpr std::size_t CAPTURE_LIMIT = 512;

/**
 * @brief Самое длинное имя слова, которое находит подсветка синтаксиса, байты.
 *
 * Длиннее ff слов не читает (@c FF_TOKEN_SIZE − 1): такое слово — не слово.
 */
constexpr std::size_t MAX_NAME_BYTES = 255;

/**
 * @brief Подсветка синтаксиса при 16 цветах — в полноэкранном редакторе и в редакторе
 *        строки (разделы 8.1, 7.4).
 *
 * Слова управления — ярко-жёлтым, как приглашение, неизвестные слова —
 * ярко-красным, комментарии — бирюзовым, строки — ярко-зелёным, числа —
 * ярко-сиреневым, новые имена — белым, входы областей — ярко-бирюзовым;
 * слова словаря — цветом текста.
 */
constexpr moka::editor::theme THEME_16{.comment = "\x1b[36m",
                                       .string = "\x1b[92m",
                                       .number = "\x1b[95m",
                                       .keyword = "\x1b[93m",
                                       .name = "\x1b[97m",
                                       .local = "\x1b[96m",
                                       .unknown = "\x1b[91m"};

/**
 * @brief Подсветка при 8 цветах: те же роли теми из восьми цветов, что есть, — без
 *        новых имён и входов областей.
 */
constexpr moka::editor::theme THEME_8{.comment = "\x1b[36m",
                                      .string = "\x1b[32m",
                                      .number = "\x1b[35m",
                                      .keyword = "\x1b[33m",
                                      .unknown = "\x1b[31m"};

/**
 * @brief Подсветка при 4 цветах: слова управления — ярко-жёлтым, неизвестные — красным;
 *        другим ролям цветов в палитре не осталось.
 */
constexpr moka::editor::theme THEME_4{.keyword = "\x1b[93m", .unknown = "\x1b[31m"};

/** @brief Подсветка при 2 цветах: слова управления — полужирным, неизвестные — подчёркнутыми. */
constexpr moka::editor::theme THEME_2{.keyword = "\x1b[1m", .unknown = "\x1b[4m"};

/**
 * @brief Выбирает подсветку синтаксиса по числу цветов видеорежима.
 * @param colors Сколько цветов в палитре (moka::vt::display::color_count()).
 * @return Тема.
 */
const moka::editor::theme &editor_theme(int colors)
{
    if (colors >= 16)
        return moka::shell::p::THEME_16;
    if (colors >= 8)
        return moka::shell::p::THEME_8;
    if (colors >= 4)
        return moka::shell::p::THEME_4;
    return moka::shell::p::THEME_2;
}


/**
 * @brief Возвращает сообщение о прерывании.
 * @param ff Движок: по нему выбирается язык сообщения.
 * @return Сообщение.
 */
const char *interrupt_message(ff_t *ff)
{
    return FF_TR(ff, FF_TR_EN("Interrupted."), FF_TR_RU("Прервано."));
}

/**
 * @brief Проверяет, есть ли файл.
 * @param path Путь.
 * @return @c true, если файл есть.
 */
bool file_exists(const char *path)
{
    struct stat status{};
    return ::stat(path, &status) == 0;
}

/**
 * @brief Выделяет память таблицам libfort: в PSRAM, а если там нет места, —
 *        во внутренней ОЗУ.
 *
 * Готовую таблицу libfort рисует в один буфер, и он во много раз больше
 * её текста: у @c .pr с 13 свойствами — 70 КБ одним куском на 7 КБ текста
 * (замер на ПК). Столько внутренняя ОЗУ не даёт, а PSRAM даёт. Память
 * возвращает @c heap_caps_free(): она освобождает память любой кучи. Нет
 * памяти нигде — @c nullptr, и слово отвечает ошибкой −59.
 *
 * @param size Байты.
 * @return Память или @c nullptr.
 */
void *table_malloc(std::size_t size)
{
    return heap_caps_malloc_prefer(size, 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT,
                                   moka::shell::p::MALLOC_CAPS);
}

/**
 * @brief Считает слова, которые определил код Форта: их пишет в файл ff_save().
 * @param ff Движок.
 * @return Сколько таких слов — без встроенных и без слов хоста.
 */
std::size_t forth_word_count(const ff_t *ff)
{
    std::size_t count = 0;
    ff_word_info_t info{};
    for (std::size_t i = 0; i < ff_word_count(ff); ++i)
        if (ff_word_at(ff, i, &info) && !(info.flags & (FF_WORD_HOST | FF_WORD_STATIC)))
            ++count;
    return count;
}

/**
 * @brief Делает из вывода Форта строку для сообщения редактора.
 *
 * Последовательности ESC — цвет предупреждений — пропадают, переводы
 * строк и другие управляющие знаки становятся пробелами, пробелы подряд
 * — одним.
 *
 * @param output Вывод Форта.
 * @return Строка без пробелов в начале и в конце.
 */
std::string plain_text(std::string_view output)
{
    std::string text;
    std::size_t index = 0;
    while (index < output.size())
    {
        const std::uint8_t byte = static_cast<std::uint8_t>(output[index]);
        if (byte == moka::vt::ESC)
        {
            ++index;
            if (index < output.size() && output[index] == '[')
            {
                ++index;
                while (index < output.size() && (output[index] < 0x40 || output[index] > 0x7E))
                    ++index;
            }
            ++index;
            continue;
        }
        if (byte <= 0x20)
        {
            if (!text.empty() && text.back() != ' ')
                text.push_back(' ');
        }
        else
            text.push_back(output[index]);
        ++index;
    }
    if (!text.empty() && text.back() == ' ')
        text.pop_back();
    return text;
}

/**
 * @brief Находит, с какого байта начинается знак текста.
 * @param text Текст UTF-8.
 * @param chars Сколько знаков пропустить с начала.
 * @return Смещение, байты; за концом текста — его длина.
 */
std::size_t char_offset(std::string_view text, int chars)
{
    std::size_t index = 0;
    for (int i = 0; i < chars && index < text.size(); ++i)
        index = moka::vt::utf8::next(text, index);
    return index;
}

}


// Открытые

/**
 * @brief Создаёт оболочку; движок и задачу запускает start().
 * @param terminal Терминал; должен быть запущен и жить дольше оболочки.
 * @param sd_card Карта памяти для файла истории и файлов Форта; должна жить дольше оболочки.
 * @param wifi Станция Wi-Fi для слов Wi-Fi; должна жить дольше оболочки.
 * @param upgrade Фоновая проверка обновлений; должна жить дольше оболочки.
 * @param clock Служба часов для слов часов; должна жить дольше оболочки.
 */
moka::shell::forth::forth(moka::vt::terminal &terminal, const moka::sd_card &sd_card,
                          moka::wifi::station &wifi, moka::upgrade::service &upgrade,
                          moka::clock::service &clock)
    : _terminal{terminal}
    , _sd_card{sd_card}
    , _wifi{wifi}
    , _upgrade{upgrade}
    , _clock{clock}
    , _task{nullptr}
    , _ff{nullptr, &ff_free}
    , _history{moka::vt::HISTORY_BYTES, moka::vt::HISTORY_LINES}
    , _history_file{sd_card}
    , _editor{terminal, _history}
    , _line_highlighter{}
    , _input_history{moka::shell::p::INPUT_HISTORY_BYTES, moka::shell::p::INPUT_HISTORY_LINES}
    , _input_editor{terminal, _input_history}
    , _prompt{}
    , _prompt_length{0}
    , _prompt_width{0}
    , _source{}
    , _has_output{false}
    , _last_yield_us{0}
    , _is_running{false}
    , _is_interrupted{false}
    , _is_board_test_running{false}
    , _is_button_pressed{false}
    , _is_loading_words{false}
    , _edit_name{}
    , _is_edit_requested{false}
    , _clipboard{}
    , _capture{nullptr}
{
    // Слова Форта дополняются и подсвечиваются в строке оболочки; строку
    // слова accept набирают для программы, и там дополнять и подсвечивать
    // нечего.
    _editor.set_word_source(this);
    _line_highlighter.set_dictionary(this);
    _editor.set_highlight_source(&_line_highlighter);

    // Новое значение свойства video.mode (pr!, pr-reset) сразу включает
    // видеорежим; значение при запуске терминалу передаёт moka::app.
    moka::shell::properties::video_mode.set_change_handler(
        [this](const int &mode)
        {
            set_video_mode(mode);
        });
    // Новое значение свойства language сразу переключает язык движка;
    // значение при запуске движок получает, когда создаётся
    // (create_engine()).
    moka::shell::properties::language.set_change_handler(
        [this](const std::string &code)
        {
            if (_ff)
                ff_set_lang(_ff.get(), code.c_str());
        });
}

/**
 * @brief Запускает задачу оболочки.
 */
void moka::shell::forth::start()
{
    const int core = moka::core_usage::quiet_core();
    xTaskCreatePinnedToCore(&moka::shell::forth::task, "shell", moka::shell::p::TASK_STACK, this,
                            moka::shell::p::TASK_PRIORITY, &_task,
                            core >= 0 ? core : tskNO_AFFINITY);
    assert(_task);
}

/**
 * @brief Передаёт нажатие кнопки K1 проверке платы, если она идёт.
 *
 * Проверка рисует из задачи оболочки, а метод вызывает главная задача,
 * поэтому он только отмечает нажатие; проверке его передаёт board_test().
 *
 * @return @c true, если нажатие досталось проверке платы.
 */
bool moka::shell::forth::button_pressed()
{
    if (!_is_board_test_running)
        return false;
    _is_button_pressed = true;
    return true;
}

/**
 * @brief Прерывает выполняющийся код Форта: Ctrl+C или короткое нажатие K1.
 *
 * Вызывается терминалом (moka::vt::terminal::interrupt()) — из задач ввода
 * по Ctrl+C и из главной задачи по K1; принятое прерывание терминал
 * дополняет сбросом непрочитанного ввода. Метод просит ff остановиться
 * (ff_request_abort()) и отмечает прерывание: ждущие слова (@c key,
 * @c ekey, @c accept, @c ms, @c tone, @c board-test) замечают его не
 * позже чем через @c moka::shell::p::WAIT_STEP_MS и сразу возвращаются.
 * Пока код не выполняется, прерывать нечего, и Ctrl+C остаётся обычной
 * клавишей — в редакторе строки она отменяет строку.
 *
 * @return @c true, если выполнялся код Форта и прерывание принято.
 */
bool moka::shell::forth::interrupt()
{
    if (!_is_running)
        return false;
    _is_interrupted = true;
    ff_request_abort(_ff.get());
    return true;
}

/**
 * @brief Перебирает слова Форта для дополнения по Tab (moka::vt::word_source).
 *
 * Слова — из словаря ff (ff_word_at()): каждое имя, которое находит
 * интерпретатор, по одному разу. Слова, которые заслонило новое слово с
 * тем же именем, и скрытые служебные слова ff пропускаются. Имена живут
 * в словаре, а пока набирается строка, код Форта не выполняется и
 * словарь не меняется.
 *
 * @param visit Вызывается для каждого слова.
 */
void moka::shell::forth::for_each_word(const std::function<void(std::string_view)> &visit)
{
    if (!_ff)
        return;
    const std::size_t count = ff_word_count(_ff.get());
    ff_word_info_t info;
    for (std::size_t index = 0; index < count; ++index)
    {
        if (ff_word_at(_ff.get(), index, &info)
            && (info.flags & (FF_WORD_HIDDEN | FF_WORD_SHADOWED)) == 0 && info.name[0])
            visit(info.name);
    }
}

/**
 * @brief Говорит подсветке синтаксиса, что за слово находит имя (moka::editor::dictionary).
 *
 * Слово ищется, как его ищет интерпретатор, но не отмечается
 * использованным (ff_lookup()): иначе каждое слово, которое редактор
 * показал, выглядело бы использованным для @c wordsused.
 *
 * @param name Имя.
 * @return Что за слово.
 */
moka::editor::dictionary::word_kind moka::shell::forth::find(std::string_view name)
{
    std::array<char, moka::shell::p::MAX_NAME_BYTES + 1> text{};
    if (!_ff || name.size() > moka::shell::p::MAX_NAME_BYTES)
        return moka::editor::dictionary::word_kind::unknown;
    std::copy(name.begin(), name.end(), text.begin());
    ff_word_info_t info{};
    if (!ff_lookup(_ff.get(), text.data(), &info))
        return moka::editor::dictionary::word_kind::unknown;
    return (info.flags & FF_WORD_IMMEDIATE) ? moka::editor::dictionary::word_kind::immediate
                                            : moka::editor::dictionary::word_kind::word;
}

/**
 * @brief Прерывает код Форта из ждущего слова, которое заметило прерывание.
 *
 * Бросает исключение −28, прерывание пользователем по стандарту Forth.
 * Его, как и прерывание по ff_request_abort(), ff не даёт перехватить
 * никакому @c catch, и ff_eval() возвращает @c FF_ERR_ABORTED. Так
 * прерывание действует, даже если слово — последнее в строке и ff больше
 * нигде не проверил бы просьбу остановиться.
 */
void moka::shell::forth::throw_interrupt()
{
    ff_throwf(_ff.get(), moka::shell::p::USER_INTERRUPT, "%s",
              moka::shell::p::interrupt_message(_ff.get()));
}

/**
 * @brief Выводит текст на терминал и отмечает, что после строки был вывод.
 *
 * Через него выводят и слова Форта: от отметки зависит, где встанет знак
 * @c ^ под ошибкой (mark_error()). Пока редактор пересобирает слово,
 * текст не выводится, а собирается для его сообщения (@c _capture) —
 * первые @c moka::shell::p::CAPTURE_LIMIT байтов.
 *
 * @param text Байты потока вывода.
 */
void moka::shell::forth::write(std::string_view text)
{
    if (_capture)
    {
        const std::size_t room = moka::shell::p::CAPTURE_LIMIT
            - std::min(_capture->size(), moka::shell::p::CAPTURE_LIMIT);
        _capture->append(text.substr(0, room));
        return;
    }
    _terminal.write(text);
    _has_output = true;
}

/**
 * @brief Ждёт байт ввода — для слова @c key.
 *
 * Ждёт шагами по @c moka::shell::p::WAIT_STEP_MS, чтобы заметить прерывание.
 * Байт, прочитанный уже после прерывания, — из сброшенного ввода, и слову
 * его не отдают.
 *
 * @return Байт 0–255 или @c -1, если выполнение прервали.
 */
int moka::shell::forth::wait_byte()
{
    while (!_is_interrupted)
    {
        const int byte = _terminal.read(moka::shell::p::WAIT_STEP_MS);
        if (byte >= 0 && !_is_interrupted)
            return byte;
    }
    return -1;
}

/**
 * @brief Ждёт событие клавиатуры — для слов @c ekey и @c accept.
 *
 * Ждёт шагами по @c moka::shell::p::WAIT_STEP_MS, чтобы заметить прерывание.
 * Событие, прочитанное уже после прерывания, — из сброшенного ввода, и
 * слову его не отдают.
 *
 * @return Событие или ничего, если выполнение прервали.
 */
std::optional<moka::vt::key_event> moka::shell::forth::wait_key()
{
    while (!_is_interrupted)
    {
        const std::optional<moka::vt::key_event> key =
            _terminal.read_key(moka::shell::p::WAIT_STEP_MS);
        if (key && !_is_interrupted)
            return key;
    }
    return std::nullopt;
}

/**
 * @brief Ждёт заданное время — для слов @c ms и @c tone.
 *
 * Ждёт шагами не длиннее @c moka::shell::p::WAIT_STEP_MS и возвращается
 * раньше, если выполнение прервали (is_interrupted()). Пока ждёт, процессор
 * достаётся другим задачам.
 *
 * @param duration_ms Сколько ждать, мс.
 */
void moka::shell::forth::wait(int duration_ms)
{
    const std::int64_t end_us = esp_timer_get_time() + std::int64_t{duration_ms} * 1000;
    while (!_is_interrupted)
    {
        const std::int64_t left_us = end_us - esp_timer_get_time();
        if (left_us <= 0)
            return;
        const std::int64_t step_ms =
            std::min<std::int64_t>(left_us / 1000 + 1, moka::shell::p::WAIT_STEP_MS);
        vTaskDelay(pdMS_TO_TICKS(static_cast<std::uint32_t>(step_ms)));
    }
}

/**
 * @brief Читает строку для слова @c accept.
 *
 * Строка набирается своим редактором строки со своей историей, с того
 * места, где стоит курсор: после вопроса, который вывела программа. Если
 * курсор ждёт переноса после последнего столбца, строка начинается со
 * следующей строки экрана.
 *
 * Если выполнение прервали (Ctrl+C, K1), строка отменяется, как
 * отменяет её Ctrl+C: набранное остаётся на экране с @c ^C, курсор
 * уходит на новую строку.
 *
 * @return Набранная строка или ничего, если выполнение прервали; строка
 *         действительна до следующего вызова.
 */
std::optional<std::string_view> moka::shell::forth::read_line()
{
    if (_terminal.is_wrap_pending())
        write("\n");
    _has_output = true;
    _input_editor.start(std::string_view{}, _terminal.columns(), _terminal.cursor_column());
    moka::vt::line_edit::result result = moka::vt::line_edit::result::editing;
    while (result == moka::vt::line_edit::result::editing)
    {
        const std::optional<moka::vt::key_event> key = wait_key();
        if (!key)
        {
            _input_editor.feed(moka::vt::key_event{moka::vt::ETX});
            return std::nullopt;
        }
        result = _input_editor.feed(*key);
    }
    if (result != moka::vt::line_edit::result::accepted)
        return std::nullopt;
    _input_history.add(_input_editor.line());
    return _input_editor.line();
}

/**
 * @brief Включает видеорежим терминала — для свойства @c video.mode.
 *
 * Экран создаётся заново, его текст пропадает (moka::vt::terminal::set_mode()).
 * Буфер кадра оставляет в куче память Форта и запас (heap_reserve()):
 * если на всё изображение её сверх них не хватает, изображение ниже, и
 * оболочка предупреждает, сколько строк на экране из скольких: иначе
 * короткий экран выдал бы только полноэкранный редактор, у которого
 * нижняя строка — на последней строке экрана.
 *
 * @param mode Номер видеорежима в таблице moka::vt::display.
 * @return @c false, если такого видеорежима нет.
 */
bool moka::shell::forth::set_video_mode(int mode)
{
    if (mode < 0 || mode >= moka::vt::display::mode_count())
        return false;
    _terminal.set_heap_reserve(heap_reserve());
    _terminal.set_mode(mode);
    _has_output = true;
    const int rows = _terminal.rows();
    const int full_rows = _terminal.full_rows();
    if (rows < full_rows)
    {
        std::array<char, 160> message{};
        std::snprintf(message.data(), message.size(),
                      FF_TR(_ff.get(),
                            FF_TR_EN("Not enough memory for the whole image: %d rows of %d."),
                            FF_TR_RU("Памяти хватило не на всё изображение: строк %d из %d.")),
                      rows, full_rows);
        report_warning(message.data());
    }
    return true;
}

/**
 * @brief Проводит проверку платы и ждёт, пока она закончится.
 *
 * Терминал на это время приостанавливается (moka::vt::terminal::suspend())
 * и отдаёт проверке монитор, клавиатуру PS/2 и генератор звука; вывод, в
 * том числе журнал проверки, идёт в модель экрана и в UART0. Задача
 * оболочки опрашивает проверку каждые @c moka::shell::p::POLL_PERIOD_MS и
 * передаёт ей нажатия K1 (button_pressed()). Проверка заканчивается по Esc
 * на клавиатуре PS/2 или по одиночному ESC с терминала ПК, за которым
 * @c moka::vt::ESCAPE_TIME_OUT_MS ничего не пришло; прочий ввод с UART0 на
 * это время пропускается. Затем терминал включает свой видеорежим и
 * рисует экран заново.
 */
void moka::shell::forth::board_test()
{
    write(FF_TR(_ff.get(), FF_TR_EN("Board test. Press Esc to return to the shell.\n"),
                FF_TR_RU("Проверка платы. Esc — возврат в оболочку.\n")));
    _is_button_pressed = false;
    _is_board_test_running = true;
    // Запас — и для буферов кадра проверки, и для буфера кадра терминала,
    // который вернёт resume().
    _terminal.set_heap_reserve(heap_reserve());
    _terminal.suspend();
    {
        // Проверка — в куче, а не на стеке оболочки: один видеоконтроллер
        // занимает около килобайта.
        const std::unique_ptr<moka::board_test> test =
            std::make_unique<moka::board_test>(_terminal.sound(), heap_reserve());
        while (!test->is_done() && !_is_interrupted)
        {
            // Ожидание ввода с UART0 — заодно и пауза между опросами.
            const std::optional<moka::vt::key_event> key =
                _terminal.read_key(moka::shell::p::POLL_PERIOD_MS);
            if (key && *key == moka::vt::key_event{moka::vt::ESC})
                break;
            if (_is_button_pressed.exchange(false))
                test->button_pressed();
            test->poll();
        }
    }
    _terminal.resume();
    _is_board_test_running = false;
}

/**
 * @brief Выводит сводку памяти — для слова @c memstat.
 *
 * Каждое значение — своя строка: подпись, точки до общей ширины и число
 * байтов (moka::shell::labelled), как в сведениях @c .pr.
 *
 * Куча — та, из которой берёт @c malloc, во внутренней ОЗУ
 * (@c moka::shell::p::MALLOC_CAPS): сколько в ней свободно, наибольший
 * свободный кусок и меньше всего свободного с запуска. PSRAM — сколько
 * свободно в её куче и сколько в ней всего; эту память дают только по
 * запросу (moka::external_allocator), и строк PSRAM нет, если кучи PSRAM
 * нет. Форт — сколько из предела @c moka::shell::p::MEMORY_LIMIT держит ff
 * (ff_unused()), и сам предел; память под слова и строки ff берёт
 * кусками, поэтому число растёт ступенями. Стек оболочки — сколько его
 * самое большее занимали с запуска, и его размер. Числа собираются до
 * вывода, чтобы вывод сводки сам в них не попал.
 */
void moka::shell::forth::memstat()
{
    const std::size_t heap_free = heap_caps_get_free_size(moka::shell::p::MALLOC_CAPS);
    const std::size_t heap_largest = heap_caps_get_largest_free_block(moka::shell::p::MALLOC_CAPS);
    const std::size_t heap_lowest = heap_caps_get_minimum_free_size(moka::shell::p::MALLOC_CAPS);
    const std::size_t psram_free = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    const std::size_t psram_total = heap_caps_get_total_size(MALLOC_CAP_SPIRAM);
    const std::size_t forth_used = moka::shell::p::MEMORY_LIMIT - ff_unused(_ff.get());
    // Слово выполняет задача оболочки, так что её стек — стек текущей задачи.
    const std::size_t stack = static_cast<std::size_t>(moka::shell::p::TASK_STACK);
    const std::size_t stack_used = stack - uxTaskGetStackHighWaterMark(nullptr);

    ff_t *const ff = _ff.get();
    const struct
    {
        const char *label;
        std::size_t bytes;
        bool is_shown;
    } rows[] = {
        {FF_TR(ff, FF_TR_EN("Heap free"), FF_TR_RU("Куча, свободно")), heap_free, true},
        {FF_TR(ff, FF_TR_EN("Heap largest block"), FF_TR_RU("Куча, наибольший кусок")),
         heap_largest, true},
        {FF_TR(ff, FF_TR_EN("Heap lowest free"), FF_TR_RU("Куча, меньше всего свободно")),
         heap_lowest, true},
        {FF_TR(ff, FF_TR_EN("PSRAM free"), FF_TR_RU("PSRAM, свободно")), psram_free,
         psram_total != 0},
        {FF_TR(ff, FF_TR_EN("PSRAM total"), FF_TR_RU("PSRAM, всего")), psram_total,
         psram_total != 0},
        {FF_TR(ff, FF_TR_EN("Forth used"), FF_TR_RU("Форт, занято")), forth_used, true},
        {FF_TR(ff, FF_TR_EN("Forth limit"), FF_TR_RU("Форт, предел")),
         moka::shell::p::MEMORY_LIMIT, true},
        {FF_TR(ff, FF_TR_EN("Shell stack peak"), FF_TR_RU("Стек оболочки, пик")), stack_used,
         true},
        {FF_TR(ff, FF_TR_EN("Shell stack size"), FF_TR_RU("Стек оболочки, размер")), stack,
         true},
    };

    // Столбец — по всем подписям, и строк PSRAM тоже: без PSRAM он не
    // сдвигается.
    int column = 0;
    for (const auto &row : rows)
        column = std::max(column, moka::shell::labelled::width({row.label}));

    std::string text;
    for (const auto &row : rows)
    {
        if (!row.is_shown)
            continue;
        std::array<char, 32> bytes{};
        std::snprintf(bytes.data(), bytes.size(),
                      FF_TR(ff, FF_TR_EN("%zu bytes"), FF_TR_RU("%zu байт")), row.bytes);
        text += moka::shell::labelled::line(row.label, column, bytes.data());
    }
    write(text);
}

/**
 * @brief Просит открыть слово в полноэкранном редакторе — для слова @c edit.
 *
 * Редактор откроется, когда выполнится строка, в которой было слово
 * (evaluate()), и если в ней не было ошибки; из нескольких просьб в одной
 * строке исполняется последняя.
 *
 * @param name Имя слова.
 */
void moka::shell::forth::request_edit(std::string_view name)
{
    _edit_name.assign(name);
    _is_edit_requested = true;
}

/**
 * @brief Сохраняет словарь на SD-карту — для слова @c save (раздел 7.7).
 *
 * Слова, определённые кодом Форта, ff пишет текстом (ff_save()) в
 * @c moka.new; только записанный целиком, он становится
 * @c moka.ff, а прежний @c moka.ff — @c moka.bak. Так прежний
 * словарь цел, если записать не удалось — кончилось место, вынули карту.
 * Без карты, если файл не записать или не переименовать, — ошибка
 * ввода-вывода в слове. Иначе оболочка сообщает, сколько слов записано.
 * Что ff не может записать, о том он предупреждает сам.
 */
void moka::shell::forth::save()
{
    ff_t *const ff = _ff.get();
    std::array<char, 64> new_path{};
    std::array<char, 64> path{};
    std::array<char, 64> old_path{};
    if (!_sd_card.mounted() || !words_path(moka::shell::p::NEW_WORDS_FILE, new_path)
        || !words_path(moka::shell::p::WORDS_FILE, path)
        || !words_path(moka::shell::p::OLD_WORDS_FILE, old_path))
    {
        ff_throwf(ff, moka::shell::p::FILE_IO_ERROR,
                  FF_TR(ff, FF_TR_EN("No SD card to save the words to."),
                        FF_TR_RU("Нет SD-карты, сохранить слова некуда.")));
        return;
    }

    if (ff_save(ff, new_path.data()) != FF_OK)
    {
        std::remove(new_path.data());
        return;
    }
    // FAT не переименовывает файл поверх другого: прежний moka.bak
    // убирается раньше.
    std::remove(old_path.data());
    if (moka::shell::p::file_exists(path.data()) && std::rename(path.data(), old_path.data()) != 0)
    {
        ff_throwf(ff, moka::shell::p::FILE_IO_ERROR,
                  FF_TR(ff, FF_TR_EN("Can't rename %s to %s: %s."),
                        FF_TR_RU("Не удалось переименовать %s в %s: %s.")),
                  path.data(), old_path.data(), std::strerror(errno));
        return;
    }
    if (std::rename(new_path.data(), path.data()) != 0)
    {
        const int error = errno;
        // Прежний словарь — на место: при запуске загрузится он.
        std::rename(old_path.data(), path.data());
        ff_throwf(ff, moka::shell::p::FILE_IO_ERROR,
                  FF_TR(ff, FF_TR_EN("Can't rename %s to %s: %s."),
                        FF_TR_RU("Не удалось переименовать %s в %s: %s.")),
                  new_path.data(), path.data(), std::strerror(error));
        return;
    }

    std::array<char, 128> text{};
    std::snprintf(
        text.data(), text.size(),
        FF_TR(ff, FF_TR_EN("Words saved to %s: %zu.\n"), FF_TR_RU("Слов сохранено в %s: %zu.\n")),
        path.data(), moka::shell::p::forth_word_count(ff));
    write(text.data());
}

/**
 * @brief Предупреждает: сообщение ярко-жёлтым, как предупреждения ff (trace_callback()).
 * @param message Сообщение.
 */
void moka::shell::forth::report_warning(std::string_view message)
{
    report(moka::shell::p::WARNING_COLOUR,
           FF_TR(_ff.get(), FF_TR_EN("Warning: "), FF_TR_RU("Предупреждение: ")), message);
}

/**
 * @brief Сколько байтов кучи оставляет свободными буфер кадра при смене видеорежима.
 *
 * Память Форта, которую он ещё не занял, — чтобы её хватало в любом
 * видеорежиме, — и запас @c moka::shell::p::SYSTEM_RESERVE для остального.
 *
 * @return Запас, байты.
 */
std::size_t moka::shell::forth::heap_reserve() const
{
    const std::size_t forth_room = _ff ? ff_unused(_ff.get()) : moka::shell::p::MEMORY_LIMIT;
    return moka::shell::p::SYSTEM_RESERVE + forth_room;
}

/**
 * @brief Открывает файл так, как его открывают файловые слова Форта и
 *        @c load, — для них и для слов оболочки, которые берут путь
 *        (@c firmware-update).
 *
 * Относительный путь отсчитывается от корня SD-карты; без карты такой
 * файл не откроется.
 *
 * @param path Путь, как его дала программа.
 * @param mode Режим @c fopen().
 * @return Открытый файл или @c nullptr, если открыть не удалось (@c errno — почему).
 */
std::FILE *moka::shell::forth::open_file(const char *path, const char *mode) const
{
    if (path[0] == '/')
        return std::fopen(path, mode);

    std::array<char, 256> full_path{};
    const int length =
        std::snprintf(full_path.data(), full_path.size(), "%s/%s", _sd_card.mount_point(), path);
    if (length < 0 || static_cast<std::size_t>(length) >= full_path.size())
    {
        errno = ENAMETOOLONG;
        return nullptr;
    }
    return std::fopen(full_path.data(), mode);
}


// Закрытые

/**
 * @brief Задача оболочки.
 * @param arg Оболочка.
 */
void moka::shell::forth::task(void *arg)
{
    static_cast<moka::shell::forth *>(arg)->run();
}

/**
 * @brief Вывод ff (ff_platform_t::vprintf): форматирует текст и выводит его на терминал.
 * @param context Оболочка.
 * @param format Формат @c printf.
 * @param args Аргументы формата.
 * @return Длина текста, как у @c vprintf.
 */
int moka::shell::forth::print_callback(void *context, const char *format, va_list args)
{
    return static_cast<moka::shell::forth *>(context)->print(format, args);
}

/**
 * @brief Сообщения ff (ff_platform_t::vtracef): предупреждения и трассировка.
 *
 * Сообщение выводится с начала строки экрана и кончается переводом
 * строки; предупреждение — ярко-жёлтым и со словом «Warning:» на языке
 * движка. Ошибки ff сюда не передаёт: их возвращает ff_eval(), и их
 * выводит report_error(). Пока загружается сохранённый словарь
 * (load_words()), предупреждения «не уникально» не выводятся: файл
 * определяет слово заново, если его определили заново до @c save.
 *
 * @param context Оболочка.
 * @param error Код сообщения с признаком важности (@c FF_SEV_*).
 * @param format Формат @c printf.
 * @param args Аргументы формата.
 * @return Длина текста, как у @c vprintf.
 */
int moka::shell::forth::trace_callback(void *context, ff_error_t error, const char *format,
                                       va_list args)
{
    moka::shell::forth &shell = *static_cast<moka::shell::forth *>(context);
    if (shell._is_loading_words && FF_ERR_CODE(error) == FF_ERR_NON_UNIQUE)
        return 0;
    shell.start_line();
    // Предупреждение может прийти и из ff_new(), когда движка у оболочки
    // ещё нет: тогда — по-английски.
    const char *const language = shell._ff ? ff_lang(shell._ff.get()) : nullptr;
    const bool is_warning = FF_ERR_SEV(error) == FF_SEV_WARNING;
    std::array<char, moka::vt::style::SGR_SIZE> sgr{};
    const std::string_view restore = shell._terminal.current_style().sgr(sgr);
    if (is_warning)
    {
        shell.write(moka::shell::p::WARNING_COLOUR);
        shell.write(FF_TR_LANG(language, FF_TR_EN("Warning: "), FF_TR_RU("Предупреждение: ")));
    }
    const int length = shell.print(format, args);
    if (is_warning)
        shell.write(restore);
    shell.write("\n");
    return length;
}

/**
 * @brief Сторожевой таймер ff (ff_platform_t::watchdog): отдаёт процессор долгому коду.
 *
 * ff вызывает его через каждые 65 536 команд. Раз в
 * @c moka::shell::p::YIELD_PERIOD_US задача оболочки отдаёт процессор на
 * один такт планировщика: иначе долгий цикл Форта отнимал бы ядро у задачи
 * простоя, и сработал бы сторожевой таймер задач ESP-IDF (раздел 5.3
 * документа об устройстве).
 *
 * @param context Оболочка.
 * @param opcodes Сколько команд выполнено с начала вызова ff_eval().
 * @return Всегда @c FF_WD_CONTINUE: прерывает выполнение не он.
 */
ff_watchdog_action_t moka::shell::forth::watchdog_callback(void *context, std::uint64_t opcodes)
{
    static_cast<void>(opcodes);
    moka::shell::forth &shell = *static_cast<moka::shell::forth *>(context);
    if (esp_timer_get_time() - shell._last_yield_us >= moka::shell::p::YIELD_PERIOD_US)
    {
        vTaskDelay(1);
        shell._last_yield_us = esp_timer_get_time();
    }
    // Просьба ff_request_abort() могла прийти между вызовами и пропасть:
    // отметка прерывания её повторяет.
    return shell._is_interrupted ? FF_WD_ABORT : FF_WD_CONTINUE;
}

/**
 * @brief Открывает файл для Форта (ff_platform_t::open_file) — через open_file().
 * @param context Оболочка.
 * @param path Путь, как его дала программа.
 * @param mode Режим @c fopen().
 * @return Открытый файл или @c nullptr, если открыть не удалось (@c errno — почему).
 */
std::FILE *moka::shell::forth::open_file_callback(void *context, const char *path, const char *mode)
{
    return static_cast<const moka::shell::forth *>(context)->open_file(path, mode);
}

/**
 * @brief Ширина вывода ff (ff_platform_t::columns): столбцы экрана.
 *
 * @c man подгоняет под неё справку и спрашивает её каждый раз, поэтому
 * справка ложится в строки экрана в любом видеорежиме.
 *
 * @param context Оболочка.
 * @return Столбцы экрана.
 */
int moka::shell::forth::columns_callback(void *context)
{
    return static_cast<moka::shell::forth *>(context)->_terminal.columns();
}

/**
 * @brief Цикл оболочки: приглашение, строка, выполнение. Не возвращает управление.
 *
 * Сначала читается история строк из файла на SD-карте и создаётся
 * движок; затем оболочка становится получателем прерывания терминала
 * (interrupt()), выводит подсказку и загружает сохранённый словарь
 * (load_words()). Прошивку, которую загрузчик запустил «на пробу» после
 * обновления, оболочка затем подтверждает
 * (moka::firmware::slot::confirm_running()) и сообщает об этом: если
 * сохранённый словарь роняет новую прошивку, она себя не подтвердит, и
 * загрузчик вернётся к прежней. Выполненная строка попадает в историю и
 * в файл, отменённая (Ctrl+C) — никуда. Если на движок не хватило памяти,
 * оболочка сообщает об этом, и её задача кончается, — тогда прошивка не
 * подтверждается тоже.
 */
void moka::shell::forth::run()
{
    _history_file.load(_history);
    if (!create_engine())
    {
        std::array<char, moka::vt::style::SGR_SIZE> sgr{};
        const std::string_view restore = _terminal.current_style().sgr(sgr);
        write(moka::shell::p::ERROR_COLOUR);
        write("Not enough memory for the Forth engine.");
        write(restore);
        write("\n");
        _task = nullptr;
        vTaskDelete(nullptr);
        return;
    }
    _terminal.set_interrupt_handler(this);

    // Заставку ff оболочка не выводит: версия ff — в сведениях о плате
    // (moka::app::hello()), а здесь — подсказка.
    write("\n");
    write(FF_TR(_ff.get(),
                FF_TR_EN("\x1b[1mwords\x1b[0m lists the words, "
                         "\x1b[1mman dup\x1b[0m describes dup.\n"),
                FF_TR_RU("\x1b[1mwords\x1b[0m выводит слова, "
                         "\x1b[1mman dup\x1b[0m описывает dup.\n")));
    load_words();

    // Оболочка запустилась и загрузила словарь: прошивка работает. Если её
    // запустили «на пробу» после обновления, она подтверждает себя, и
    // загрузчик больше не вернётся к прежней (раздел 7.9).
    if (moka::firmware::slot::confirm_running())
        write(FF_TR(_ff.get(), FF_TR_EN("The new firmware has started and confirmed itself.\n"),
                    FF_TR_RU("Новая прошивка запустилась и подтвердила себя.\n")));

    while (true)
    {
        start_line();
        // Подключение к Wi-Fi и проверка обновлений идут в фоне: что с
        // ними стало, оболочка сообщает здесь, а не посреди набираемой
        // строки.
        moka::shell::wifi_words::report_change(_ff.get());
        moka::shell::firmware_words::report_upgrade(_ff.get());
        update_prompt();
        // Подсветка — видом полноэкранного редактора для этого видеорежима,
        // поверх вида текста, который оставила программа.
        std::array<char, moka::vt::style::SGR_SIZE> sgr{};
        _line_highlighter.start(
            moka::shell::p::editor_theme(moka::vt::display::color_count(_terminal.mode())),
            _terminal.current_style().sgr(sgr));
        _editor.start(std::string_view{_prompt.data(), _prompt_length}, _terminal.columns());
        moka::vt::line_edit::result result = moka::vt::line_edit::result::editing;
        while (result == moka::vt::line_edit::result::editing)
        {
            // Подсветка обновляется, когда клавиши перестали приходить.
            std::optional<moka::vt::key_event> key =
                _terminal.read_key(moka::shell::p::HIGHLIGHT_DELAY_MS);
            if (!key)
            {
                _editor.highlight();
                key = _terminal.read_key(-1);
            }
            if (key)
                result = _editor.feed(*key);
        }
        if (result != moka::vt::line_edit::result::accepted)
            continue;
        const std::string_view line = _editor.line();
        if (_history.add(line))
            _history_file.append(line);
        evaluate(line);
    }
}

/**
 * @brief Создаёт движок ff — на языке свойства @c language — и добавляет в
 *        его словарь слова оболочки.
 * @return @c false, если на движок не хватило памяти.
 */
bool moka::shell::forth::create_engine()
{
    ff_platform_t platform{};
    platform.context = this;
    platform.vprintf = &moka::shell::forth::print_callback;
    platform.vtracef = &moka::shell::forth::trace_callback;
    platform.watchdog = &moka::shell::forth::watchdog_callback;
    platform.mem_limit = moka::shell::p::MEMORY_LIMIT;
    platform.open_file = &moka::shell::forth::open_file_callback;
    platform.columns = &moka::shell::forth::columns_callback;
    // Язык текстов ff — свойство language; ff_new() читает его один раз.
    platform.lang = moka::shell::properties::language.value().c_str();
    // Таблицы libfort — и ff, и .pr — рисуются в PSRAM: libfort одна на
    // всех, и память ей задают для всей программы.
    ft_set_memory_funcs(&moka::shell::p::table_malloc, &heap_caps_free);
    _ff.reset(ff_new(&platform));
    if (!_ff)
        return false;
    if (moka::shell::terminal_words::register_words(_ff.get()) != FF_OK)
        MOKA_LOGW("Shell words not registered: %s.", ff_strerror(_ff.get()));
    if (moka::shell::property_words::register_words(_ff.get()) != FF_OK)
        MOKA_LOGW("Property words not registered: %s.", ff_strerror(_ff.get()));
    if (moka::shell::firmware_words::register_words(_ff.get()) != FF_OK)
        MOKA_LOGW("Firmware words not registered: %s.", ff_strerror(_ff.get()));
    if (moka::shell::wifi_words::register_words(_ff.get()) != FF_OK)
        MOKA_LOGW("Wi-Fi words not registered: %s.", ff_strerror(_ff.get()));
    if (moka::shell::log_words::register_words(_ff.get()) != FF_OK)
        MOKA_LOGW("Log words not registered: %s.", ff_strerror(_ff.get()));
    if (moka::shell::clock_words::register_words(_ff.get()) != FF_OK)
        MOKA_LOGW("Clock words not registered: %s.", ff_strerror(_ff.get()));
    MOKA_LOGD("Forth engine created; free memory %zu kB.",
              heap_caps_get_free_size(moka::shell::p::MALLOC_CAPS) / 1024);
    return true;
}

/**
 * @brief Выполняет строку и сообщает об ошибке, если она была.
 *
 * После строки вне определения, если стек пуст, освобождаются временные
 * строки ff: тогда ни на стеке, ни в незаконченном определении их адресов
 * нет (раздел 7.3 документа об устройстве).
 *
 * @param line Набранная строка.
 */
void moka::shell::forth::evaluate(std::string_view line)
{
    std::copy(line.begin(), line.end(), _source.begin());
    _source[line.size()] = '\0';
    // Своя копия строки: слова, которые сами читают строку редактором,
    // меняют его строку, пока выполняется эта.
    const std::string_view source{_source.data(), line.size()};
    _has_output = false;
    _last_yield_us = esp_timer_get_time();
    _is_interrupted = false;
    _is_edit_requested = false;
    _is_running = true;
    const ff_error_t error = ff_eval(_ff.get(), _source.data());
    _is_running = false;
    if (error != FF_OK)
        report_error(source, error, nullptr);
    // Строку незаконченного определения или комментария подсветка
    // разбирает вместе со следующими строками; ошибка определение бросает.
    if (is_top_level())
        _line_highlighter.clear_lines();
    else
        _line_highlighter.add_line(source);
    if (is_top_level() && ff_depth(_ff.get()) == 0)
        ff_release_strings(_ff.get());
    if (error == FF_OK && _is_edit_requested)
        edit();
}

/**
 * @brief Открывает в полноэкранном редакторе слово, которое просило слово @c edit.
 *
 * Текст слова — тот, что выводит @c see (ff_word_source()), для нового
 * имени — заготовка определения. У слова без текста — встроенного в ff
 * или слова терминала — и у слишком длинного текста редактор не
 * открывается: оболочка сообщает об ошибке. Не открывается он и без
 * @c moka::shell::p::EDITOR_HEAP свободной кучи.
 *
 * Пока редактор открыт, код Форта не выполняется, и Ctrl+C — обычная
 * клавиша: она копирует выделение. Клавиши и события мыши читаются, пока
 * редактор не закончит, а экран рисуется, когда ввод иссяк: вставка из
 * терминала ПК не рисует экран на каждый знак. Сохраняет текст
 * save_text().
 *
 * Синтаксис подсвечивается по словарю ff (find()), а вид подсветки —
 * сколько ролей различать и чем — зависит от числа цветов видеорежима
 * (moka::shell::p::editor_theme()).
 */
void moka::shell::forth::edit()
{
    ff_t *const ff = _ff.get();
    _is_edit_requested = false;
    std::string name;
    name.swap(_edit_name);

    std::string text;
    moka::editor::position cursor{};
    if (const ff_word_t *const word = ff_find(ff, name.c_str()))
    {
        const char *const source = ff_word_source(ff, word);
        if (!source)
        {
            report_failure(ff_strerror(ff));
            return;
        }
        text.assign(source);
        // Текст see кончается переводом строки: в редакторе за ним была бы
        // пустая строка.
        if (!text.empty() && text.back() == '\n')
            text.pop_back();
    }
    else
    {
        // Заготовка — в том виде, в каком see выводит определения; курсор —
        // на месте тела.
        text = ": " + name + "\n    \n;";
        cursor = moka::editor::position{.line = 1, .byte = 4};
    }

    if (text.size() > moka::editor::MAX_TEXT_BYTES)
    {
        std::array<char, 160> message{};
        std::snprintf(message.data(), message.size(),
                      FF_TR(ff,
                            FF_TR_EN("'%s' is too long to edit: %zu bytes, the editor takes "
                                     "%zu at most."),
                            FF_TR_RU("«%s» слишком длинное для редактора: %zu байт, а он берёт "
                                     "не больше %zu.")),
                      name.c_str(), text.size(), moka::editor::MAX_TEXT_BYTES);
        report_failure(message.data());
        return;
    }
    if (heap_caps_get_free_size(moka::shell::p::MALLOC_CAPS) < moka::shell::p::EDITOR_HEAP)
    {
        report_failure(FF_TR(ff, FF_TR_EN("Not enough memory for the editor."),
                             FF_TR_RU("Не хватает памяти для редактора.")));
        return;
    }

    std::array<char, 64> too_long{};
    std::snprintf(too_long.data(), too_long.size(),
                  FF_TR(ff, FF_TR_EN("The text would be longer than %zu KB."),
                        FF_TR_RU("Текст стал бы длиннее %zu КБ.")),
                  moka::editor::MAX_TEXT_BYTES / 1024);
    const moka::editor::messages messages{
        .hint = FF_TR(ff, FF_TR_EN("^S save  Esc quit  ^Z undo  Alt+Z redo  Shift+arrows select"),
                      FF_TR_RU("^S сохранить  Esc выход  ^Z отменить  Alt+Z вернуть")),
        .modified = FF_TR(ff, FF_TR_EN("modified"), FF_TR_RU("изменён")),
        .quit_question =
            FF_TR(ff, FF_TR_EN("Save the changes? Y — save, N — don't save, Esc — back."),
                  FF_TR_RU("Сохранить изменения? Y — да, N — нет, Esc — вернуться.")),
        .too_long = too_long.data()};
    const std::unique_ptr<moka::editor::editor> editor =
        std::make_unique<moka::editor::editor>(_terminal, messages, _clipboard);
    editor->set_dictionary(this);
    editor->set_theme(
        moka::shell::p::editor_theme(moka::vt::display::color_count(_terminal.mode())));
    editor->start(name, text, cursor, _terminal.columns(), _terminal.rows());
    text = std::string{};

    bool is_quit_after_save = false;
    while (true)
    {
        if (!_terminal.is_input_ready())
            editor->draw();
        const std::optional<moka::vt::input_event> event = _terminal.read_event(-1);
        if (!event)
            continue;
        const moka::vt::key_event *const key = std::get_if<moka::vt::key_event>(&*event);
        const moka::vt::mouse_event *const mouse = std::get_if<moka::vt::mouse_event>(&*event);
        const moka::editor::editor::result result = key ? editor->feed(*key) : editor->feed(*mouse);
        if (result == moka::editor::editor::result::quit)
            break;
        if (result == moka::editor::editor::result::editing)
            continue;
        // Ответ Y на вопрос о потерях повторяет прошлое сохранение — и выход после него.
        if (result != moka::editor::editor::result::confirmed)
            is_quit_after_save = result == moka::editor::editor::result::save_and_quit;
        if (save_text(*editor, name, result == moka::editor::editor::result::confirmed)
            && is_quit_after_save)
            break;
    }
    editor->stop();
    _has_output = true;
}

/**
 * @brief Сохраняет текст редактора: пересобирает слово (ff_rebuild(), раздел 8.3).
 *
 * Слово, имя которого в заголовке редактора, заменяется текстом, а слова
 * после него компилируются заново; слова ещё нет — текст его определяет.
 * Вывод Форта за это время собирается и показывается в сообщении
 * редактора вместе с итогом. Если текст определил слово с другим именем,
 * оно — новое слово, и дальше редактор правит его: имя и заголовок
 * меняются.
 *
 * Если пересборка потеряла бы то, о чём предупреждает ff, редактор
 * спрашивает, пересобрать ли всё равно; ответ Y снова вызывает
 * save_text() с @p allow_losses. Ошибка в тексте ставит курсор на своё
 * место. Ctrl+C и K1 прерывают пересборку, как строку: слова остаются
 * прежними.
 *
 * @param editor Редактор.
 * @param name Имя правленого слова; меняется, если текст определил другое.
 * @param allow_losses Пересобирать, даже если что-то потеряется.
 * @return @c true, если текст сохранён.
 */
bool moka::shell::forth::save_text(moka::editor::editor &editor, std::string &name,
                                   bool allow_losses)
{
    ff_t *const ff = _ff.get();
    const std::string source{editor.text()};
    const ff_word_t *const word = ff_find(ff, name.c_str());
    std::string output;
    _capture = &output;
    _last_yield_us = esp_timer_get_time();
    _is_interrupted = false;
    _is_running = true;
    ff_rebuild_info_t info{};
    const ff_error_t error = ff_rebuild(ff, word, source.c_str(), allow_losses, &info);
    _is_running = false;
    _capture = nullptr;
    const std::string said = moka::shell::p::plain_text(output);

    if (error == FF_OK)
    {
        std::array<char, 192> message{};
        if (info.replaced && info.rebuilt == 0)
            std::snprintf(message.data(), message.size(),
                          FF_TR(ff, FF_TR_EN("'%s' compiled."), FF_TR_RU("«%s» скомпилировано.")),
                          name.c_str());
        else if (info.replaced)
            std::snprintf(message.data(), message.size(),
                          FF_TR(ff, FF_TR_EN("'%s' compiled; words after it compiled again: %zu."),
                                FF_TR_RU("«%s» скомпилировано; слов после него скомпилировано "
                                         "заново: %zu.")),
                          name.c_str(), info.rebuilt);
        else
        {
            // Слова текста добавлены в словарь: дальше правится самое новое.
            // Встроенные слова ff_word_at() даёт последними, поэтому оно —
            // последнее из остальных.
            const std::string old_name = name;
            ff_word_info_t newest{};
            for (std::size_t index = ff_word_count(ff); index-- > 0;)
            {
                if (ff_word_at(ff, index, &newest)
                    && (newest.flags & (FF_WORD_STATIC | FF_WORD_HOST)) == 0)
                {
                    name = newest.name;
                    break;
                }
            }
            editor.set_title(name);
            if (word)
                std::snprintf(message.data(), message.size(),
                              FF_TR(ff, FF_TR_EN("'%s' defined; '%s' stays as it was."),
                                    FF_TR_RU("«%s» определено, а «%s» осталось прежним.")),
                              name.c_str(), old_name.c_str());
            else
                std::snprintf(message.data(), message.size(),
                              FF_TR(ff, FF_TR_EN("'%s' defined."), FF_TR_RU("«%s» определено.")),
                              name.c_str());
        }
        std::string text{message.data()};
        if (!said.empty())
        {
            text.push_back(' ');
            text.append(said);
        }
        editor.mark_saved(text);
        return true;
    }

    // Потери: ff предупредил о них и ничего не изменил.
    if (error == FF_ERR_UNSUPPORTED && !allow_losses && !info.in_source)
    {
        std::string question = said;
        if (!question.empty())
            question.push_back(' ');
        question.append(FF_TR(ff, FF_TR_EN("Rebuild anyway, losing that? Y — yes, N — no."),
                              FF_TR_RU("Всё равно пересобрать, потеряв это? Y — да, N — нет.")));
        editor.ask(question);
        return false;
    }

    std::string message{_is_interrupted && error == FF_ERR_ABORTED
                            ? moka::shell::p::interrupt_message(ff)
                            : ff_strerror(ff)};
    if (!said.empty())
    {
        message.push_back(' ');
        message.append(said);
    }
    if (info.in_source && ff_err_line(ff) >= 1)
        editor.show_error(
            message,
            moka::editor::position{.line = static_cast<std::size_t>(ff_err_line(ff) - 1),
                                   .byte = static_cast<std::size_t>(std::max(ff_err_pos(ff), 0))});
    else
        editor.show_message(message);
    return false;
}

/**
 * @brief Загружает сохранённый словарь: файл @c moka.ff с SD-карты (раздел 7.7).
 *
 * Без карты или без файла ничего не делает. Загрузку, как и строку,
 * прерывают Ctrl+C и K1. Об ошибке оболочка сообщает с номером строки
 * файла, и словарь остаётся таким, каким его сделали строки до неё; иначе
 * — сколько слов загружено.
 */
void moka::shell::forth::load_words()
{
    std::array<char, 64> path{};
    if (!_sd_card.mounted() || !words_path(moka::shell::p::WORDS_FILE, path)
        || !moka::shell::p::file_exists(path.data()))
        return;

    ff_t *const ff = _ff.get();
    _has_output = false;
    _last_yield_us = esp_timer_get_time();
    _is_interrupted = false;
    _is_loading_words = true;
    _is_running = true;
    const ff_error_t error = ff_load(ff, path.data());
    _is_running = false;
    _is_loading_words = false;
    // Редактор открывает только слово edit, набранное в строке.
    _is_edit_requested = false;
    if (error != FF_OK)
        report_error({}, error, path.data());
    else
    {
        std::array<char, 128> text{};
        std::snprintf(text.data(), text.size(),
                      FF_TR(ff, FF_TR_EN("Words loaded from %s: %zu.\n"),
                            FF_TR_RU("Слов загружено из %s: %zu.\n")),
                      path.data(), moka::shell::p::forth_word_count(ff));
        start_line();
        write(text.data());
    }
    if (ff_depth(ff) == 0)
        ff_release_strings(ff);
}

/**
 * @brief Собирает путь файла словаря на SD-карте.
 * @param name Имя файла.
 * @param path Путь: точка монтирования карты и имя.
 * @return @c false, если путь не поместился.
 */
bool moka::shell::forth::words_path(std::string_view name, std::array<char, 64> &path) const
{
    const int length = std::snprintf(path.data(), path.size(), "%s/%.*s", _sd_card.mount_point(),
                                     static_cast<int>(name.size()), name.data());
    return length >= 0 && static_cast<std::size_t>(length) < path.size();
}

/**
 * @brief Сообщает об ошибке: знак @c ^ под её местом и сообщение ff красным.
 *
 * Место отмечается, только если ошибка случилась в самой строке; ошибку в
 * загружаемом файле описывает сообщение. Ошибку файла, который загружает
 * сама оболочка, сообщение начинает с пути файла и номера строки в нём.
 * Прерывание (Ctrl+C, K1) — не ошибка: о нём одно и то же ярко-жёлтое
 * сообщение, чем бы ни был занят код, — ждал ли он в слове терминала или
 * считал.
 *
 * @param line Строка, на которой случилась ошибка; пустая — для файла.
 * @param error Код ошибки из ff_eval() или ff_load().
 * @param file Файл, который загружала оболочка, или @c nullptr для строки.
 */
void moka::shell::forth::report_error(std::string_view line, ff_error_t error, const char *file)
{
    const int position = ff_err_pos(_ff.get());
    if (!file && ff_err_line(_ff.get()) == 1 && position >= 0
        && static_cast<std::size_t>(position) <= line.size())
        mark_error(line, static_cast<std::size_t>(position));
    start_line();
    // Цвет сообщения — только на сообщение: потом возвращается вид текста,
    // который оставила программа.
    std::array<char, moka::vt::style::SGR_SIZE> sgr{};
    const std::string_view restore = _terminal.current_style().sgr(sgr);
    // После ff_request_abort() у ff своё сообщение, с числом выполненных
    // операций, а у ждущих слов — своё; для пользователя это одно прерывание.
    if (_is_interrupted && error == FF_ERR_ABORTED)
    {
        write(moka::shell::p::WARNING_COLOUR);
        write(moka::shell::p::interrupt_message(_ff.get()));
    }
    else
    {
        write(moka::shell::p::ERROR_COLOUR);
        if (file)
        {
            std::array<char, 128> where{};
            std::snprintf(where.data(), where.size(),
                          FF_TR(_ff.get(), FF_TR_EN("Error in %s, line %d: "),
                                FF_TR_RU("Ошибка в %s, строка %d: ")),
                          file, ff_err_line(_ff.get()));
            write(where.data());
        }
        else
            write(FF_TR(_ff.get(), FF_TR_EN("Error: "), FF_TR_RU("Ошибка: ")));
        write(ff_strerror(_ff.get()));
    }
    write(restore);
    write("\n");
}

/**
 * @brief Сообщает об ошибке без места в строке: сообщение красным, как у report_error().
 * @param message Сообщение.
 */
void moka::shell::forth::report_failure(std::string_view message)
{
    report(moka::shell::p::ERROR_COLOUR,
           FF_TR(_ff.get(), FF_TR_EN("Error: "), FF_TR_RU("Ошибка: ")), message);
}

/**
 * @brief Выводит сообщение оболочки своим цветом с начала строки экрана.
 *
 * Цвет — только на сообщение: после него возвращается вид текста,
 * который оставила программа.
 *
 * @param colour Последовательность цвета.
 * @param label Начало сообщения: «Error: », «Warning: ».
 * @param message Сообщение.
 */
void moka::shell::forth::report(std::string_view colour, std::string_view label,
                                std::string_view message)
{
    start_line();
    std::array<char, moka::vt::style::SGR_SIZE> sgr{};
    const std::string_view restore = _terminal.current_style().sgr(sgr);
    write(colour);
    write(label);
    write(message);
    write(restore);
    write("\n");
}

/**
 * @brief Ставит знак @c ^ под словом, на котором случилась ошибка.
 *
 * Если после строки ничего не выведено и она уместилась в одну строку
 * экрана, знак встаёт прямо под ней — с учётом приглашения. Иначе строка
 * выводится заново, и знак встаёт под ней: над курсором уже другой
 * вывод или конец перенесённой строки. Длинная строка выводится не вся, а
 * столько, сколько помещается в строку экрана вокруг ошибки. Знак —
 * красный, как сообщение об ошибке.
 *
 * @param line Строка.
 * @param position Где в строке слово с ошибкой, байты.
 */
void moka::shell::forth::mark_error(std::string_view line, std::size_t position)
{
    const int columns = _terminal.columns();
    const int length = moka::vt::utf8::length(line);
    int column = moka::vt::utf8::length(line.substr(0, position));

    if (!_has_output && _prompt_width + length <= columns)
        column += _prompt_width;
    else
    {
        // Окно строки шириной в строку экрана без одного столбца — так
        // строка не переносится, — и ошибка поближе к его середине.
        const int width = columns - 1;
        const int first = length <= width ? 0 : std::clamp(column - width / 2, 0, length - width);
        const std::size_t begin = moka::shell::p::char_offset(line, first);
        const std::size_t end = moka::shell::p::char_offset(line, first + width);
        start_line();
        write(line.substr(begin, end - begin));
        write("\n");
        column -= first;
    }

    // CUF с параметром 0 сдвигает на один столбец, поэтому без сдвига — без CUF.
    if (column > 0)
    {
        std::array<char, 16> shift{};
        std::snprintf(shift.data(), shift.size(), "\x1b[%dC", column);
        write(shift.data());
    }
    // Знак — цветом ошибки, а после него — вид текста, который оставила программа.
    std::array<char, moka::vt::style::SGR_SIZE> sgr{};
    const std::string_view restore = _terminal.current_style().sgr(sgr);
    write(moka::shell::p::ERROR_COLOUR);
    write("^");
    write(restore);
    write("\n");
}

/**
 * @brief Сообщает, ждёт ли ff новую строку вне определения и комментария.
 * @return @c true, если приглашение ff — обычное «▶», а не «:▶» и не «(▶».
 */
bool moka::shell::forth::is_top_level() const
{
    const char first = ff_prompt(_ff.get())[0];
    return first != ':' && first != '(';
}

/**
 * @brief Собирает приглашение для редактора строки из приглашения ff.
 *
 * Знак ▶ в конце приглашения ff заменяется знаком
 * @c moka::shell::p::PROMPT_MARK. Приглашение — своим видом, полужирным
 * ярко-жёлтым, а после него возвращается вид текста, который оставила
 * программа (moka::vt::style::sgr()): после @c 1 @c bg и приглашение, и
 * набираемая строка — на красном фоне, как в терминале Unix.
 */
void moka::shell::forth::update_prompt()
{
    std::string_view prompt = ff_prompt(_ff.get());
    std::string_view mark{};
    if (prompt.ends_with(moka::shell::p::FF_PROMPT_MARK))
    {
        prompt.remove_suffix(moka::shell::p::FF_PROMPT_MARK.size());
        mark = moka::shell::p::PROMPT_MARK;
    }
    std::array<char, moka::vt::style::SGR_SIZE> sgr{};
    const std::string_view restore = _terminal.current_style().sgr(sgr);
    std::size_t length = 0;
    for (const std::string_view part :
         {moka::shell::p::PROMPT_STYLE, prompt, mark, restore, std::string_view{" "}})
    {
        const std::size_t size = std::min(part.size(), _prompt.size() - length);
        std::copy_n(part.data(), size, _prompt.data() + length);
        length += size;
    }
    _prompt_length = length;
    _prompt_width = moka::vt::utf8::length(prompt) + moka::vt::utf8::length(mark) + 1;
}

/**
 * @brief Форматирует текст и выводит его на терминал.
 *
 * Короткий текст форматируется на стеке, длинный — во временном буфере в
 * куче: вывод @c man или @c words бывает длиннее строки. Если кучи на
 * буфер не хватает, выводится начало текста, уместившееся на стеке:
 * текст обрезан, но программа работает дальше.
 *
 * @param format Формат @c printf.
 * @param args Аргументы формата; не расходуются.
 * @return Длина текста, как у @c vprintf, или отрицательное число при ошибке формата.
 */
int moka::shell::forth::print(const char *format, va_list args)
{
    std::array<char, 256> buffer{};
    va_list copy;
    va_copy(copy, args);
    const int length = std::vsnprintf(buffer.data(), buffer.size(), format, copy);
    va_end(copy);
    if (length < 0)
        return length;

    const std::size_t size = static_cast<std::size_t>(length);
    if (size < buffer.size())
    {
        write(std::string_view{buffer.data(), size});
        return length;
    }
    // Без исключений C++ неудачный new[] остановил бы программу.
    const std::unique_ptr<char[]> text{new (std::nothrow) char[size + 1]};
    if (!text)
    {
        write(std::string_view{buffer.data(), buffer.size() - 1});
        return length;
    }
    va_copy(copy, args);
    std::vsnprintf(text.get(), size + 1, format, copy);
    va_end(copy);
    write(std::string_view{text.get(), size});
    return length;
}

/**
 * @brief Переводит строку, если курсор не в начале строки экрана.
 *
 * Пока вывод собирается для редактора (@c _capture), перевод строки
 * добавляется к собранному, если оно не кончается им.
 */
void moka::shell::forth::start_line()
{
    if (_capture)
    {
        if (!_capture->empty() && _capture->back() != '\n')
            write("\n");
        return;
    }
    if (_terminal.cursor_column() != 0)
        write("\n");
}
