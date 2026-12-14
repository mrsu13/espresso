#pragma once

#include "moka_clock_service.h"
#include "moka_editor_dictionary.h"
#include "moka_non_copyable.h"
#include "moka_sdcard.h"
#include "moka_shell_history_file.h"
#include "moka_shell_line_highlighter.h"
#include "moka_upgrade_service.h"
#include "moka_vt_config.h"
#include "moka_vt_interrupt_handler.h"
#include "moka_vt_key_event.h"
#include "moka_vt_line_edit.h"
#include "moka_vt_line_history.h"
#include "moka_vt_terminal.h"
#include "moka_vt_word_source.h"
#include "moka_wifi_station.h"

// ff.h есть и у FatFs из ESP-IDF, поэтому главный заголовок ff — по пути
// от src/3rdparty; остальные заголовки ff находятся по путям ff::ff.
#include <ff/src/ff.h>
#include <ff_platform.h>

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <array>
#include <atomic>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>


namespace moka::editor
{

class editor;

}


namespace moka::shell
{

class forth : moka::non_copyable,
              public moka::vt::interrupt_handler,
              public moka::vt::word_source,
              public moka::editor::dictionary
{

public:

    forth(moka::vt::terminal &terminal, const moka::sd_card &sd_card,
          moka::wifi::station &wifi, moka::upgrade::service &upgrade,
          moka::clock::service &clock);

    void start();
    bool button_pressed();
    bool interrupt() override;
    void for_each_word(const std::function<void(std::string_view)> &visit) override;
    moka::editor::dictionary::word_kind find(std::string_view name) override;

    inline moka::vt::terminal &terminal();
    inline moka::wifi::station &wifi();
    inline moka::upgrade::service &upgrade();
    inline moka::clock::service &clock();
    inline bool is_interrupted() const;
    void throw_interrupt();
    void write(std::string_view text);
    int wait_byte();
    std::optional<moka::vt::key_event> wait_key();
    void wait(int duration_ms);
    std::optional<std::string_view> read_line();
    bool set_video_mode(int mode);
    void board_test();
    void memstat();
    void save();
    void request_edit(std::string_view name);
    void report_warning(std::string_view message);
    std::size_t heap_reserve() const;
    std::FILE *open_file(const char *path, const char *mode) const;

private:

    /**
     * @brief Размер приглашения: цвет, приглашение ff, возврат прежнего вида
     *        текста (moka::vt::style::sgr()) и пробел, байты.
     */
    static constexpr std::size_t PROMPT_CAPACITY = 64;

    static void task(void *arg);
    static int print_callback(void *context, const char *format, va_list args);
    static int trace_callback(void *context, ff_error_t error, const char *format, va_list args);
    static ff_watchdog_action_t watchdog_callback(void *context, std::uint64_t opcodes);
    static std::FILE *open_file_callback(void *context, const char *path, const char *mode);
    static int columns_callback(void *context);

    void run();
    bool create_engine();
    void load_words();
    bool words_path(std::string_view name, std::array<char, 64> &path) const;
    void evaluate(std::string_view line);
    void edit();
    bool save_text(moka::editor::editor &editor, std::string &name, bool allow_losses);
    void report_error(std::string_view line, ff_error_t error, const char *file);
    void report_failure(std::string_view message);
    void report(std::string_view colour, std::string_view label, std::string_view message);
    void mark_error(std::string_view line, std::size_t position);
    bool is_top_level() const;
    void update_prompt();
    int print(const char *format, va_list args);
    void start_line();

    /** @brief Терминал, с которым работает оболочка. */
    moka::vt::terminal &_terminal;

    /** @brief Карта памяти: от её корня отсчитываются относительные пути файлов Форта. */
    const moka::sd_card &_sd_card;

    /** @brief Станция Wi-Fi: её слова — moka::shell::wifi_words. */
    moka::wifi::station &_wifi;

    /**
     * @brief Фоновая проверка обновлений: о её итогах оболочка сообщает перед
     *        приглашением, а слова прошивки занимают через неё свободный слот.
     */
    moka::upgrade::service &_upgrade;

    /** @brief Служба часов: её слова — moka::shell::clock_words. */
    moka::clock::service &_clock;

    /** @brief Задача оболочки; @c nullptr, пока start() её не создал. */
    TaskHandle_t _task;

    /** @brief Движок Форта; создаётся в задаче оболочки (create_engine()). */
    std::unique_ptr<ff_t, void (*)(ff_t *)> _ff;

    /** @brief История строк: 8 КБ последних выполненных строк. */
    moka::vt::line_history _history;

    /** @brief Файл истории на SD-карте; без карты история живёт только в памяти. */
    moka::shell::history_file _history_file;

    /** @brief Редактор строки: через него набирается каждая строка. */
    moka::vt::line_edit _editor;

    /**
     * @brief Подсветка синтаксиса Форта в редакторе строки — с тем же видом, что в
     *        полноэкранном редакторе, и со строками незаконченного определения.
     */
    moka::shell::line_highlighter _line_highlighter;

    /** @brief История строк, которые набирали для слова @c accept, — своя, не история оболочки. */
    moka::vt::line_history _input_history;

    /** @brief Редактор строки для слова @c accept. */
    moka::vt::line_edit _input_editor;

    /** @brief Приглашение для редактора строки: приглашение ff в цвете и пробел. */
    std::array<char, PROMPT_CAPACITY> _prompt;

    /** @brief Длина @c _prompt, байты. */
    std::size_t _prompt_length;

    /** @brief Ширина приглашения на экране, знакоместа: по ней ставится знак @c ^ под ошибкой. */
    int _prompt_width;

    /** @brief Строка для ff_eval() — набранная строка и нулевой байт после неё. */
    std::array<char, moka::vt::MAX_LINE_BYTES + 1> _source;

    /** @brief Выводил ли что-нибудь Форт после того, как строку набрали. */
    bool _has_output;

    /** @brief Когда задача оболочки последний раз отдавала процессор, мкс от запуска. */
    std::int64_t _last_yield_us;

    /**
     * @brief Выполняется ли код Форта: тогда Ctrl+C и K1 прерывают его (раздел 7.6).
     *
     * Его читают задачи ввода и главная задача — в interrupt().
     */
    std::atomic<bool> _is_running;

    /** @brief Прерван ли выполняющийся код: ждущие слова, получив это, сразу возвращаются. */
    std::atomic<bool> _is_interrupted;

    /** @brief Идёт ли проверка платы; его читает и главная задача — в button_pressed(). */
    std::atomic<bool> _is_board_test_running;

    /** @brief Нажата ли K1 во время проверки платы: нажатие ждёт, пока его заберёт board_test(). */
    std::atomic<bool> _is_button_pressed;

    /**
     * @brief Загружает ли оболочка сохранённый словарь (load_words()): тогда
     *        предупреждения «не уникально» не выводятся.
     */
    bool _is_loading_words;

    /** @brief Имя слова, которое просит открыть в редакторе слово @c edit (request_edit()). */
    std::string _edit_name;

    /**
     * @brief Просило ли слово @c edit открыть редактор: он откроется, когда строка
     *        выполнится (edit()).
     */
    bool _is_edit_requested;

    /**
     * @brief Буфер обмена полноэкранного редактора.
     *
     * Он живёт в оболочке, а не в редакторе: вырезанное в одном слове
     * вставляется в другое и после выхода из редактора.
     */
    std::string _clipboard;

    /**
     * @brief Куда собирается вывод Форта вместо терминала; @c nullptr — на терминал.
     *
     * Пока редактор пересобирает слово (save_text()), вывод и
     * предупреждения ff на экране редактора были бы мусором: они
     * собираются здесь, и редактор показывает их в своём сообщении.
     */
    std::string *_capture;
};

}


// Реализация

// Открытые

/**
 * @brief Возвращает терминал оболочки — для слов Форта.
 * @return Терминал.
 */
moka::vt::terminal &moka::shell::forth::terminal()
{
    return _terminal;
}

/**
 * @brief Возвращает станцию Wi-Fi — для слов Wi-Fi.
 * @return Станция.
 */
moka::wifi::station &moka::shell::forth::wifi()
{
    return _wifi;
}

/**
 * @brief Возвращает фоновую проверку обновлений — для слов прошивки.
 * @return Служба обновлений.
 */
moka::upgrade::service &moka::shell::forth::upgrade()
{
    return _upgrade;
}

/**
 * @brief Возвращает службу часов — для слов часов.
 * @return Служба часов.
 */
moka::clock::service &moka::shell::forth::clock()
{
    return _clock;
}

/**
 * @brief Сообщает, прерван ли выполняющийся код Форта — для ждущих слов.
 * @return @c true, если с начала строки пришли Ctrl+C или нажатие K1.
 */
bool moka::shell::forth::is_interrupted() const
{
    return _is_interrupted;
}
