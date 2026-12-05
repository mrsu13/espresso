/**
 * @file moka_vt_terminal.h
 * @brief Объявление терминала moka::vt::terminal.
 */

/**
 * @file moka_vt_terminal.cpp
 * @brief Терминал: экран на VGA, ввод с клавиатуры PS/2 и UART0, копия вывода в UART0.
 */

#include "moka_vt_terminal.h"

#include "moka_core_usage.h"
#include "moka_log.h"
#include "moka_ps2_keyboard.h"
#include "moka_ps2_keyboard_layouts.h"
#include "moka_ps2_mouse.h"
#include "moka_ps2_ps2_controller.h"
#include "moka_ps2_virtual_key.h"
#include "moka_sound_square_waveform_generator.h"
#include "moka_vga_config.h"
#include "moka_vt_controls.h"
#include "moka_vt_keys.h"

#include <driver/uart.h>
#include <driver/uart_vfs.h>
#include <esp_err.h>

#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <span>
#include <variant>


/**
 * @class moka::vt::terminal
 * @brief Терминал: экран на мониторе VGA, ввод с клавиатуры PS/2 и UART0, копия вывода в UART0.
 *
 * Всё, что выводят программы, — поток байтов UTF-8 с последовательностями
 * VT220 (раздел 6.2 документа об устройстве). write() заменяет в нём
 * одиночный LF на CR LF, передаёт его разборщику, а тот — экрану, и
 * дословно повторяет его в UART0, так что терминал ПК показывает то же,
 * что монитор. Затем рисуются изменения экрана.
 *
 * Ввод — один поток байтов, как от терминала VT220: нажатия клавиш PS/2
 * задача ввода переводит в те же байты, что шлёт терминал ПК
 * (moka::vt::key_sequence()), а байты с UART0 принимает другая задача; обе
 * кладут их в одну очередь, которую читает read(), а read_key() собирает из
 * этих байтов события клавиатуры moka::vt::key_event. Ctrl+C обе задачи
 * сначала передают получателю прерывания (set_interrupt_handler()): если
 * тот его принял, Ctrl+C в ввод не попадает, а непрочитанный ввод
 * сбрасывается, как в терминале Unix (interrupt()). Места в очереди
 * задачи ввода не ждут: лишние байты отбрасываются, поэтому Ctrl+C
 * доходит, даже когда программа не читает ввод. Shift+PgUp и Shift+PgDn
 * на основном экране листают историю экрана и в ввод не попадают; любая
 * другая клавиша возвращает показ к текущим строкам.
 *
 * Раскладка клавиатуры PS/2 — US, а с включённым SCROLL LOCK — русская
 * ЙЦУКЕН: его индикатор и показывает раскладку. Переключают её клавиша
 * SCROLL LOCK и Ctrl+Shift без других клавиш (moka::vt::layout_switch).
 * Терминал ПК шлёт знаки в своей раскладке, и этой она не касается.
 *
 * Мышь — как в xterm: пока программа просит отчёты мыши (@c CSI ?1000h,
 * @c ?1002h или @c ?1003h вместе с @c ?1006h — кодировкой SGR), терминал
 * показывает указатель мыши PS/2 и кладёт в ввод её отчёты —
 * <tt>ESC [ < b ; x ; y M</tt> и <tt>m</tt>, — те же, что шлёт терминал
 * ПК; read_event() отдаёт их событиями мыши moka::vt::mouse_event, а
 * read_key() пропускает. Без просьбы мышь не видна и ничего не шлёт.
 *
 * Курсор мигает по таймеру FreeRTOS. Звонок BEL подаёт генератор звука.
 * Журнал ESP-IDF после begin() идёт через терминал, поэтому его строки не
 * сбивают экран терминала ПК.
 *
 * suspend() отдаёт монитор, клавиатуру PS/2 и генератор звука другой
 * программе — проверке платы: видеоконтроллер терминала останавливается и
 * освобождает буфер кадра, а задача клавиатуры перестаёт брать клавиши.
 * Вывод тем временем идёт в модель экрана и в UART0, ввод с UART0 — в
 * очередь ввода. resume() включает видеорежим терминала снова и рисует
 * экран целиком.
 */


namespace
{

/** @brief Метка журнала файла: её берут макросы MOKA_LOGE … MOKA_LOGV (moka_log.h). */
constexpr const char *MOKA_LOG_TAG = "vt";

}


namespace moka::vt::p
{

/**
 * @brief Держит мьютекс, пока жив объект.
 */
class guard : moka::non_copyable
{

public:

    explicit guard(SemaphoreHandle_t mutex);
    ~guard();

private:

    /** @brief Захваченный мьютекс. */
    SemaphoreHandle_t _mutex;
};

/** @brief Последовательный порт терминала — UART0, тот же, что у консоли ESP-IDF. */
constexpr uart_port_t UART_PORT = UART_NUM_0;

/** @brief Терминал, через который идёт журнал ESP-IDF; @c nullptr — журнал идёт мимо. */
moka::vt::terminal *log_terminal = nullptr;


}


// Открытые

/**
 * @brief Создаёт терминал; вывод, ввод и задачи запускает begin().
 */
moka::vt::terminal::terminal()
    : _display{}
    , _mode{-1}
    , _heap_reserve{moka::vga::DEFAULT_HEAP_RESERVE}
    , _screen{}
    , _parser{}
    , _renderer{}
    , _input_parser{}
    , _is_input_flushed{false}
    , _sound{}
    , _lock{nullptr}
    , _input{nullptr}
    , _blink_timer{nullptr}
    , _keyboard_task{nullptr}
    , _keyboard_released{nullptr}
    , _layout_switch{}
    , _interrupt_handler{nullptr}
    , _uart_task{nullptr}
    , _previous_log{nullptr}
    , _log_line{}
    , _is_suspended{false}
    , _is_cursor_on{true}
    , _is_mouse_on{false}
    , _mouse{}
    , _mouse_column{0}
    , _mouse_row{0}
    , _last_byte{0}
{
}

/**
 * @brief Останавливает терминал: журнал возвращается к прежнему выводу, задачи и таймер удаляются.
 *
 * Приложение живёт, пока работает плата, и на деле терминал не уничтожается.
 */
moka::vt::terminal::~terminal()
{
    if (moka::vt::p::log_terminal == this)
    {
        esp_log_set_vprintf(_previous_log);
        moka::vt::p::log_terminal = nullptr;
    }
    if (_blink_timer)
        xTimerDelete(_blink_timer, portMAX_DELAY);
    if (_keyboard_task)
        vTaskDelete(_keyboard_task);
    if (_uart_task)
    {
        vTaskDelete(_uart_task);
        uart_driver_delete(moka::vt::p::UART_PORT);
    }
    if (_keyboard_released)
        vSemaphoreDelete(_keyboard_released);
    if (_input)
        vQueueDelete(_input);
    if (_lock)
        vSemaphoreDelete(_lock);
}

/**
 * @brief Запускает терминал.
 *
 * Включает видеорежим @p mode с запасом памяти терминала
 * (set_heap_reserve()), контроллер PS/2 (клавиатура
 * на порту 0, раскладка драйвера — US, русскую по SCROLL LOCK даёт
 * moka::vt::key_sequence()), переключение раскладки по Ctrl+Shift, драйвер
 * UART0, задачи ввода, мигание курсора и вывод журнала ESP-IDF через
 * терминал. Без чего терминал работать не может, проверяется
 * @c ESP_ERROR_CHECK.
 *
 * @param mode Номер видеорежима в таблице moka::vt::display; если буфер
 *        кадра не вместит и строки знаков, включается
 *        @c moka::vt::DEFAULT_MODE.
 */
void moka::vt::terminal::begin(int mode)
{
    _lock = xSemaphoreCreateMutex();
    _input = xQueueCreate(moka::vt::INPUT_QUEUE_LENGTH, 1);
    _keyboard_released = xSemaphoreCreateBinary();
    assert(_lock && _input && _keyboard_released);

    // Буферы генератора звука — сейчас, раньше буфера кадра, а не при
    // первом звуке: первым может прозвучать звук проверки платы, когда
    // буфер кадра терминала освобождён, и буферы звука легли бы посреди
    // его памяти, разбив её на куски.
    _sound.init();
    set_mode(mode);

    moka::ps2::ps2_controller::begin(moka::ps2::ps2_preset::keyboard_port_0_mouse_port_1);
    moka::ps2::keyboard *const keyboard = moka::ps2::ps2_controller::keyboard();
    keyboard->set_layout(&moka::ps2::US_LAYOUT);
    // Ctrl+Shift переключает SCROLL LOCK — русскую раскладку — в задаче
    // драйвера, до того как она соберёт следующее нажатие: оно придёт уже
    // в новой раскладке, как бы быстро его ни набрали.
    keyboard->on_virtual_key = [this, keyboard](moka::ps2::virtual_key *vk, bool is_down)
    {
        if (_layout_switch.feed(*vk, is_down))
            keyboard->toggle_scroll_lock();
    };

    // С драйвером UART принимает байты по прерыванию, а консоль ESP-IDF
    // пишет через тот же драйвер, а не в обход него.
    ESP_ERROR_CHECK(uart_driver_install(moka::vt::p::UART_PORT, moka::vt::UART_RX_BUFFER,
                                        moka::vt::UART_TX_BUFFER, 0, nullptr, 0));
    uart_vfs_dev_use_driver(moka::vt::p::UART_PORT);

    const int core = moka::core_usage::quiet_core();
    const BaseType_t affinity = core >= 0 ? core : tskNO_AFFINITY;
    xTaskCreatePinnedToCore(&moka::vt::terminal::keyboard_task, "vt_keyboard",
                            moka::vt::KEYBOARD_TASK_STACK, this, moka::vt::INPUT_TASK_PRIORITY,
                            &_keyboard_task, affinity);
    xTaskCreatePinnedToCore(&moka::vt::terminal::uart_task, "vt_uart", moka::vt::UART_TASK_STACK,
                            this, moka::vt::INPUT_TASK_PRIORITY, &_uart_task, affinity);
    assert(_keyboard_task && _uart_task);

    _blink_timer = xTimerCreate("vt_blink", pdMS_TO_TICKS(moka::vt::BLINK_PERIOD_MS), pdTRUE, this,
                                &moka::vt::terminal::blink);
    assert(_blink_timer);
    xTimerStart(_blink_timer, portMAX_DELAY);

    moka::vt::p::log_terminal = this;
    _previous_log = esp_log_set_vprintf(&moka::vt::terminal::log_vprintf);
}

/**
 * @brief Выводит текст на монитор и в UART0.
 *
 * Одиночный LF заменяется на CR LF, как в терминале Unix: модель экрана,
 * как VT220, по LF только переводит строку.
 *
 * @param text Байты UTF-8 с последовательностями VT220.
 */
void moka::vt::terminal::write(std::string_view text)
{
    const moka::vt::p::guard guard{_lock};
    put(text);
}

/**
 * @brief Читает байт ввода.
 * @param time_out_ms Сколько ждать, мс; меньше 0 — сколько потребуется.
 * @return Байт 0–255 или @c -1, если время вышло.
 */
int moka::vt::terminal::read(int time_out_ms)
{
    std::uint8_t byte = 0;
    const TickType_t ticks = time_out_ms < 0 ? portMAX_DELAY : pdMS_TO_TICKS(time_out_ms);
    return xQueueReceive(_input, &byte, ticks) == pdTRUE ? byte : -1;
}

/**
 * @brief Читает событие ввода: знак, особую клавишу или событие мыши.
 *
 * Байты ввода собирает разборщик moka::vt::input_parser, так что знак UTF-8,
 * последовательность особой клавиши или отчёт мыши — одно событие (раздел
 * 6.3 документа об устройстве). Продолжения начатой последовательности
 * метод ждёт не дольше @c moka::vt::ESCAPE_TIME_OUT_MS: ESC без
 * продолжения — клавиша Esc. Поэтому ждать он может и дольше
 * @p time_out_ms. Событие, начатое до сброса ввода (interrupt()),
 * отбрасывается. События читает одна задача; байты read() между вызовами
 * читать можно.
 *
 * @param time_out_ms Сколько ждать первого байта, мс; меньше 0 — сколько потребуется.
 * @return Событие или ничего, если время вышло.
 */
std::optional<moka::vt::input_event> moka::vt::terminal::read_event(int time_out_ms)
{
    while (true)
    {
        const bool is_pending = _input_parser.is_pending();
        const int byte = read(is_pending ? moka::vt::ESCAPE_TIME_OUT_MS : time_out_ms);
        // Ввод сбросили (interrupt()): начатое событие собрать уже не из
        // чего, и разбор начинается заново.
        if (_is_input_flushed.exchange(false))
            _input_parser.reset();
        if (byte < 0)
        {
            if (!is_pending)
                return std::nullopt;
            // Продолжения нет; если и события нет, ждать дальше.
            if (const std::optional<moka::vt::key_event> key = _input_parser.time_out())
                return *key;
            continue;
        }
        if (const std::optional<moka::vt::key_event> key =
                _input_parser.feed(static_cast<std::uint8_t>(byte)))
            return *key;
        if (const std::optional<moka::vt::mouse_event> mouse = _input_parser.take_mouse())
            return *mouse;
    }
}

/**
 * @brief Читает событие клавиатуры: знак или особую клавишу.
 *
 * То же, что read_event(), но события мыши пропускаются: их ждёт только
 * тот, кто просил отчёты мыши, — полноэкранный редактор. Если пришло
 * событие мыши, время @p time_out_ms отсчитывается заново.
 *
 * @param time_out_ms Сколько ждать первого байта, мс; меньше 0 — сколько потребуется.
 * @return Событие или ничего, если время вышло.
 */
std::optional<moka::vt::key_event> moka::vt::terminal::read_key(int time_out_ms)
{
    while (true)
    {
        const std::optional<moka::vt::input_event> event = read_event(time_out_ms);
        if (!event)
            return std::nullopt;
        if (const moka::vt::key_event *const key = std::get_if<moka::vt::key_event>(&*event))
            return *key;
    }
}

/**
 * @brief Сообщает, есть ли ввод, который ещё не прочитан.
 *
 * Сколько в очереди байтов, столько и событий не обязательно: знак UTF-8
 * или последовательность особой клавиши — несколько байтов одного события.
 *
 * @return @c true, если в очереди ввода есть хоть один байт.
 */
bool moka::vt::terminal::is_input_ready()
{
    return uxQueueMessagesWaiting(_input) > 0;
}

/**
 * @brief Включает видеорежим.
 *
 * Экран создаётся заново под новый размер: прежний текст и история экрана
 * пропадают. Буфер кадра оставляет в куче свободным запас
 * (set_heap_reserve()); если памяти сверх него на всё изображение не
 * хватает, изображение ниже и строк меньше, а если не хватает и на
 * строку знаков — включается видеорежим @c moka::vt::DEFAULT_MODE. Пока
 * терминал приостановлен, видеорежим не меняется.
 *
 * @param mode Номер видеорежима в таблице moka::vt::display.
 */
void moka::vt::terminal::set_mode(int mode)
{
    const moka::vt::p::guard guard{_lock};
    assert(!_is_suspended);
    // Память прежних экрана и буфера кадра освобождается, и новый экран
    // создаётся раньше нового буфера кадра: сетки знакомест и история
    // экрана — большие сплошные куски, а буфер кадра собирается и из
    // кусков поменьше. Если изображение выйдет ниже, start_screen() на
    // месте этого экрана создаст экран меньше.
    // Мышь — у видеоконтроллера, который сейчас остановится.
    detach_mouse();
    _renderer.reset();
    _parser.reset();
    _screen.reset();
    _display.stop();
    const moka::gfx::size grid = _display.grid_size(mode);
    _screen.emplace(grid.width, grid.height);
    _parser.emplace(*_screen);
    _last_byte = 0;
    start_display(mode);
    start_screen();
}

/**
 * @brief Задаёт, сколько байтов кучи оставляет свободными буфер кадра.
 *
 * Буфер кадра при смене видеорежима и после приостановки (resume())
 * берёт столько памяти, сколько есть сверх запаса: запас нужен тем, кто
 * берёт память потом. Задаёт его программа, которая меняет
 * видеорежимы, — из той же задачи. По умолчанию —
 * @c moka::vga::DEFAULT_HEAP_RESERVE.
 *
 * @param bytes Запас, байты.
 */
void moka::vt::terminal::set_heap_reserve(std::size_t bytes)
{
    _heap_reserve = bytes;
}

/**
 * @brief Возвращает ширину экрана.
 * @return Число столбцов.
 */
int moka::vt::terminal::columns()
{
    const moka::vt::p::guard guard{_lock};
    return _screen->columns();
}

/**
 * @brief Возвращает высоту экрана.
 * @return Число строк.
 */
int moka::vt::terminal::rows()
{
    const moka::vt::p::guard guard{_lock};
    return _screen->rows();
}

/**
 * @brief Возвращает, сколько строк было бы на экране, если бы буфер кадра вместил всё
 *        изображение видеорежима.
 *
 * Меньше rows(), если памяти на буфер кадра не хватило и изображение
 * ниже (set_mode()): так видно, что экран короче монитора.
 *
 * @return Число строк во всю высоту видеорежима.
 */
int moka::vt::terminal::full_rows()
{
    const moka::vt::p::guard guard{_lock};
    return _display.grid_size(_mode).height;
}

/**
 * @brief Возвращает, сколько цветов в палитре текущего видеорежима.
 * @return 16, 8, 4 или 2.
 */
int moka::vt::terminal::palette_size()
{
    const moka::vt::p::guard guard{_lock};
    return static_cast<int>(_display.palette().size());
}

/**
 * @brief Меняет цвет палитры текущего видеорежима (слово Форта <tt>palette!</tt>).
 *
 * Всё, что на экране этого цвета, сразу становится новым цветом
 * (moka::vt::display::set_palette_color()), а цвета ANSI, которые
 * рисуются этим цветом палитры, рисуются им и дальше
 * (moka::vt::renderer::set_palette()). Палитра остаётся до смены
 * видеорежима: проверка платы её не сбрасывает (resume()).
 *
 * @param index Номер цвета палитры.
 * @param color Новый цвет; плата показывает его ближайшим из 64 своих.
 * @return @c false, если такого цвета в палитре нет.
 */
bool moka::vt::terminal::set_palette_color(int index, moka::gfx::rgb888 color)
{
    const moka::vt::p::guard guard{_lock};
    if (_is_suspended || index < 0 || static_cast<std::size_t>(index) >= _display.palette().size())
        return false;
    _display.set_palette_color(index, color);
    if (_renderer)
        _renderer->set_palette(_display.palette());
    return true;
}

/**
 * @brief Возвращает текущий вид текста — цвета и признаки, с которыми выводятся новые знаки.
 *
 * Тот, кто выводит свой цветной текст, потом возвращает этот вид его
 * последовательностью (moka::vt::style::sgr()).
 *
 * @return Вид текста; до запуска терминала — исходный.
 */
moka::vt::style moka::vt::terminal::current_style()
{
    const moka::vt::p::guard guard{_lock};
    return _screen ? _screen->current_style() : moka::vt::style{};
}

/**
 * @brief Возвращает столбец курсора.
 *
 * По нему видно, кончился ли вывод переводом строки: тогда курсор в
 * столбце 0. После знака в последнем столбце курсор стоит на нём, пока
 * следующий знак не перенесёт его на новую строку.
 *
 * @return Столбец, с 0.
 */
int moka::vt::terminal::cursor_column()
{
    const moka::vt::p::guard guard{_lock};
    return _screen->cursor_column();
}

/**
 * @brief Сообщает, ждёт ли курсор переноса после знака в последнем столбце.
 *
 * Тогда следующий знак встанет в начало следующей строки, хотя
 * cursor_column() — последний столбец.
 *
 * @return @c true, если перенос отложен до следующего знака.
 */
bool moka::vt::terminal::is_wrap_pending()
{
    const moka::vt::p::guard guard{_lock};
    return _screen->is_wrap_pending();
}

/**
 * @brief Подаёт звук: прямоугольную волну заданной частоты.
 *
 * Звук звучит сам, метод его не ждёт. Генератор звука нельзя использовать
 * из двух задач сразу, а звонок BEL терминал подаёт из любой задачи,
 * которая выводит, поэтому звук подаётся под мьютексом терминала. Пока
 * терминал приостановлен, генератором пользуется другая программа, и звука
 * нет.
 *
 * @param frequency Частота, Гц.
 * @param duration_ms Длительность, мс.
 */
void moka::vt::terminal::tone(int frequency, int duration_ms)
{
    const moka::vt::p::guard guard{_lock};
    if (_is_suspended)
        return;
    _sound.play_sound(moka::sound::square_waveform_generator(), frequency, duration_ms,
                      moka::vt::BELL_VOLUME);
}

/**
 * @brief Обрывает звук: звуки tone() и звонок BEL, не дожидаясь их конца.
 *
 * Пока терминал приостановлен, генератор звука у другой программы, и
 * метод его не трогает.
 */
void moka::vt::terminal::stop_sound()
{
    const moka::vt::p::guard guard{_lock};
    if (_is_suspended)
        return;
    _sound.clear();
}

/**
 * @brief Заново ищет клавиатуру и мышь PS/2, которых не было.
 *
 * Найденное устройство не трогается. Сброс устройства занимает до двух
 * секунд. Мышь нужна проверке платы и программам, которые просят отчёты
 * мыши, — полноэкранному редактору.
 */
void moka::vt::terminal::check_devices()
{
    moka::ps2::keyboard *const keyboard = moka::ps2::ps2_controller::keyboard();
    if (!keyboard->is_keyboard_available())
    {
        const bool is_found = keyboard->reset();
        // Сброс ставит раскладку US; здесь она та же, но задаётся явно.
        keyboard->set_layout(&moka::ps2::US_LAYOUT);
        MOKA_LOGI("Keyboard %s.", is_found ? "found" : "not found");
    }

    moka::ps2::mouse *const mouse = moka::ps2::ps2_controller::mouse();
    if (mouse && !mouse->is_mouse_available())
    {
        const bool is_found = mouse->reset();
        MOKA_LOGI("Mouse %s.", is_found ? "found" : "not found");
    }
}

/**
 * @brief Задаёт получателя прерывания: ему задачи ввода передают Ctrl+C.
 *
 * Ctrl+C, который получатель принял, в ввод не попадает, а непрочитанный
 * ввод сбрасывается (interrupt(), раздел 7.6 документа об устройстве).
 *
 * @param handler Получатель; @c nullptr — Ctrl+C всегда обычный байт ввода.
 */
void moka::vt::terminal::set_interrupt_handler(moka::vt::interrupt_handler *handler)
{
    _interrupt_handler = handler;
}

/**
 * @brief Подаёт прерывание, как Ctrl+C: передаёт его получателю.
 *
 * Если получатель (set_interrupt_handler()) прерывание принял,
 * непрочитанный ввод сбрасывается, как в терминале Unix по Ctrl+C:
 * клавиши, нажатые, пока выполнялся прерванный код, ему уже ни к чему
 * (flush_input()). Прерывание подают задачи ввода по Ctrl+C и приложение
 * по кнопке K1.
 *
 * @return @c true, если получатель есть и принял прерывание; тогда Ctrl+C в
 *         ввод не идёт.
 */
bool moka::vt::terminal::interrupt()
{
    moka::vt::interrupt_handler *const handler = _interrupt_handler;
    if (!handler || !handler->interrupt())
        return false;
    flush_input();
    return true;
}

/**
 * @brief Приостанавливает терминал: отдаёт монитор, клавиатуру PS/2 и генератор звука другой программе.
 *
 * Видеоконтроллер терминала останавливается и уничтожается, освобождая
 * буфер кадра: двум буферам кадра памяти не хватит. Мигание курсора
 * останавливается, задача клавиатуры перестаёт брать клавиши из очереди
 * клавиатуры, и их читает другая программа; метод возвращает управление,
 * когда задача клавиатуры остановилась, — не позже чем через
 * @c moka::vt::KEYBOARD_WAIT_MS. Генератором звука другая программа
 * пользуется через sound(): терминал звонок не подаёт.
 *
 * Модель экрана, история экрана и задачи остаются: вывод идёт в модель
 * экрана и в UART0, ввод с UART0 — в очередь ввода. Экран рисует заново
 * resume().
 */
void moka::vt::terminal::suspend()
{
    {
        const moka::vt::p::guard guard{_lock};
        assert(!_is_suspended);
        // Мышь достаётся другой программе вместе с монитором.
        detach_mouse();
        _is_suspended = true;
        xTimerStop(_blink_timer, portMAX_DELAY);
        // Рисование ссылается на холст, а холст уничтожается вместе с
        // видеоконтроллером.
        _renderer.reset();
        _display.stop();
    }
    // Ждать без мьютекса: задаче клавиатуры он может понадобиться, чтобы
    // обработать уже взятую клавишу. Клавиши, взятые до её ответа, — ещё
    // для терминала.
    xSemaphoreTake(_keyboard_released, portMAX_DELAY);
}

/**
 * @brief Продолжает работу терминала после suspend().
 *
 * Включает видеорежим терминала с палитрой, какой её оставила программа
 * (set_palette_color()), и рисует экран целиком по модели экрана — с тем,
 * что было выведено за время приостановки. Если буфер кадра
 * поместился не целиком и строк стало меньше (видеоконтроллер уменьшает
 * высоту изображения, когда памяти не хватает), экран создаётся заново,
 * как при смене видеорежима. Затем снова мигает курсор, и задача
 * клавиатуры берёт клавиши.
 */
void moka::vt::terminal::resume()
{
    {
        const moka::vt::p::guard guard{_lock};
        assert(_is_suspended);
        // Видеорежим начнётся с палитры по умолчанию, а программа могла её
        // сменить: она возвращается, если видеорежим тот же.
        const std::span<const moka::gfx::rgb888> previous = _display.palette();
        std::array<moka::gfx::rgb888, 16> palette{};
        std::copy(previous.begin(), previous.end(), palette.begin());
        const std::size_t palette_size = previous.size();
        start_display(_mode);
        _is_suspended = false;
        _is_cursor_on = true;
        start_screen();
        if (_display.palette().size() == palette_size)
        {
            for (std::size_t index = 0; index < palette_size; ++index)
                _display.set_palette_color(static_cast<int>(index), palette[index]);
            _renderer->set_palette(_display.palette());
        }
        update_mouse();
        xTimerStart(_blink_timer, portMAX_DELAY);
    }
    xTaskNotifyGive(_keyboard_task);
}


// Закрытые

/**
 * @brief Задача клавиатуры: переводит нажатия клавиш PS/2 в байты ввода.
 *
 * Клавишу задача ждёт не дольше @c moka::vt::KEYBOARD_WAIT_MS, а затем
 * проверяет, не приостановлен ли терминал. Пока программа просит отчёты
 * мыши, задача ждёт клавишу не дольше @c moka::vt::MOUSE_POLL_MS и после
 * каждого ожидания переводит состояния мыши PS/2 в отчёты (poll_mouse()). Если приостановлен, она
 * сообщает об этом suspend() — клавиатура свободна — и ждёт уведомления
 * от resume(), не трогая клавиш: их читает программа, которой отдана
 * клавиатура. Задача останавливается в начале цикла, не держа ни мьютекса,
 * ни клавиши.
 *
 * @param arg Терминал.
 */
void moka::vt::terminal::keyboard_task(void *arg)
{
    moka::vt::terminal &terminal = *static_cast<moka::vt::terminal *>(arg);
    moka::ps2::keyboard *const keyboard = moka::ps2::ps2_controller::keyboard();
    moka::ps2::virtual_key_item item;
    while (true)
    {
        if (terminal._is_suspended)
        {
            xSemaphoreGive(terminal._keyboard_released);
            ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
            continue;
        }
        const bool is_mouse_on = terminal._is_mouse_on;
        if (keyboard->get_next_virtual_key(
                &item, is_mouse_on ? moka::vt::MOUSE_POLL_MS : moka::vt::KEYBOARD_WAIT_MS)
            && item.down)
            terminal.on_key(item);
        if (is_mouse_on)
            terminal.poll_mouse();
    }
}

/**
 * @brief Задача UART0: кладёт принятые байты в ввод.
 *
 * Байты принимаются по одному: ввод с клавиатуры ПК редкий, а пачка байтов
 * вставленного текста проходит тем же путём без задержек. Места в очереди
 * ввода задача не ждёт: если очередь полна, байт отбрасывается, как и
 * лишнее нажатие клавиши PS/2. Так Ctrl+C доходит до получателя
 * прерывания, даже когда программа не читает ввод, — как в терминале
 * Unix. Вставленный текст не теряется, пока помещается в очереди
 * (@c moka::vt::INPUT_QUEUE_LENGTH).
 *
 * @param arg Терминал.
 */
void moka::vt::terminal::uart_task(void *arg)
{
    moka::vt::terminal &terminal = *static_cast<moka::vt::terminal *>(arg);
    while (true)
    {
        char byte = 0;
        if (uart_read_bytes(moka::vt::p::UART_PORT, &byte, 1, portMAX_DELAY) != 1)
            continue;
        terminal.show_current_lines();
        if (byte == moka::vt::ETX && terminal.interrupt())
            continue;
        xQueueSend(terminal._input, &byte, 0);
    }
}

/**
 * @brief Мигает курсором: вызывается таймером FreeRTOS.
 *
 * Если терминал занят выводом, мигание пропускается до следующего раза:
 * задача таймеров FreeRTOS одна на всех и ждать не должна. Приостановленный
 * терминал не рисует: таймер мог сработать, пока suspend() его
 * останавливал.
 *
 * @param timer Таймер; его идентификатор — терминал.
 */
void moka::vt::terminal::blink(TimerHandle_t timer)
{
    moka::vt::terminal &terminal = *static_cast<moka::vt::terminal *>(pvTimerGetTimerID(timer));
    if (xSemaphoreTake(terminal._lock, 0) != pdTRUE)
        return;
    if (!terminal._is_suspended)
    {
        terminal._is_cursor_on = !terminal._is_cursor_on;
        terminal._renderer->draw(*terminal._screen, terminal._is_cursor_on);
    }
    xSemaphoreGive(terminal._lock);
}

/**
 * @brief Выводит строку журнала ESP-IDF через терминал.
 *
 * Если журнал пишет задача, которая уже держит мьютекс терминала, — то
 * есть изнутри вывода, — строка уходит прежним путём, прямо в UART0:
 * иначе она вклинилась бы в середину выводимой последовательности.
 * Слишком длинная строка обрезается, но конец строки у неё остаётся.
 *
 * @param format Формат @c printf.
 * @param args Аргументы формата.
 * @return Длина строки, как у @c vprintf.
 */
int moka::vt::terminal::log_vprintf(const char *format, va_list args)
{
    moka::vt::terminal *const terminal = moka::vt::p::log_terminal;
    if (!terminal || xSemaphoreGetMutexHolder(terminal->_lock) == xTaskGetCurrentTaskHandle())
        return terminal && terminal->_previous_log ? terminal->_previous_log(format, args)
                                                   : std::vprintf(format, args);

    const moka::vt::p::guard guard{terminal->_lock};
    std::array<char, moka::vt::LOG_LINE_MAX> &line = terminal->_log_line;
    const int length = std::vsnprintf(line.data(), line.size(), format, args);
    if (length < 0)
        return length;
    std::size_t size = std::min(static_cast<std::size_t>(length), line.size() - 1);
    if (static_cast<std::size_t>(length) >= line.size())
        line[size - 1] = '\n';
    terminal->put(std::string_view{line.data(), size});
    return length;
}

/**
 * @brief Включает вывод в видеорежиме с запасом памяти терминала; мьютекс уже захвачен.
 *
 * Если буфер кадра не вместил и строки знаков, включается видеорежим по
 * умолчанию @c moka::vt::DEFAULT_MODE: прежде
 * освобождается экран, чтобы его память досталась буферу кадра, а
 * start_screen() потом создаст экран заново.
 *
 * @param mode Номер видеорежима в таблице moka::vt::display.
 */
void moka::vt::terminal::start_display(int mode)
{
    _display.set_mode(mode, _heap_reserve);
    if (_display.rows() < 1 && mode != moka::vt::DEFAULT_MODE)
    {
        MOKA_LOGW("Not enough memory for video mode %d; mode %d instead.", mode,
                  moka::vt::DEFAULT_MODE);
        _parser.reset();
        _screen.reset();
        mode = moka::vt::DEFAULT_MODE;
        _display.set_mode(mode, _heap_reserve);
    }
    _mode = mode;
}

/**
 * @brief Готовит экран к рисованию на только что включённом видеорежиме; мьютекс уже захвачен.
 *
 * Экран и разборщик создаются заново, если их нет или размер экрана не
 * совпадает с размером видеорежима; иначе экран остаётся со всем текстом.
 * Рисование создаётся для нового холста и рисует экран целиком.
 */
void moka::vt::terminal::start_screen()
{
    if (!_screen || _screen->columns() != _display.columns() || _screen->rows() != _display.rows())
    {
        _parser.reset();
        _screen.reset();
        _screen.emplace(_display.columns(), _display.rows());
        _parser.emplace(*_screen);
        _last_byte = 0;
    }
    _renderer.emplace(_display.canvas(), _display.font(), _display.palette());
    render();
}

/**
 * @brief Выводит текст; мьютекс уже захвачен.
 *
 * Текст идёт кусками через небольшой буфер, в котором одиночный LF
 * заменяется на CR LF. Курсор на время вывода показывается. Если текст
 * включил или выключил отчёты мыши, мышь PS/2 отдаётся экрану или
 * отнимается у него (update_mouse()).
 *
 * @param text Байты потока вывода.
 */
void moka::vt::terminal::put(std::string_view text)
{
    _is_cursor_on = true;
    std::array<char, 64> chunk;
    std::size_t length = 0;
    for (const char byte : text)
    {
        if (length + 2 > chunk.size())
        {
            feed(std::string_view{chunk.data(), length});
            length = 0;
        }
        if (byte == '\n' && _last_byte != '\r')
            chunk[length++] = '\r';
        chunk[length++] = byte;
        _last_byte = byte;
    }
    feed(std::string_view{chunk.data(), length});
    render();
    update_mouse();
}

/**
 * @brief Передаёт байты разборщику экрана и копирует их в UART0.
 * @param bytes Байты потока вывода, уже с CR LF.
 */
void moka::vt::terminal::feed(std::string_view bytes)
{
    if (bytes.empty())
        return;
    _parser->feed(bytes);
    uart_write_bytes(moka::vt::p::UART_PORT, bytes.data(), bytes.size());
}

/**
 * @brief Рисует изменения экрана и подаёт звонок, если пришёл BEL; мьютекс уже захвачен.
 *
 * Приостановленный терминал не рисует — resume() нарисует экран целиком, —
 * и звонок пропускает: генератором звука пользуется другая программа.
 */
void moka::vt::terminal::render()
{
    if (_is_suspended)
    {
        _screen->take_bell();
        return;
    }
    _renderer->draw(*_screen, _is_cursor_on);
    if (_screen->take_bell())
        _sound.play_sound(moka::sound::square_waveform_generator(), moka::vt::BELL_FREQUENCY,
                          moka::vt::BELL_DURATION_MS, moka::vt::BELL_VOLUME);
}

/**
 * @brief Возвращает показ к текущим строкам, если он был сдвинут в историю экрана.
 */
void moka::vt::terminal::show_current_lines()
{
    const moka::vt::p::guard guard{_lock};
    if (_screen->view_offset() == 0)
        return;
    _screen->reset_view();
    render();
}

/**
 * @brief Обрабатывает нажатие клавиши PS/2.
 *
 * Shift+PgUp и Shift+PgDn на основном экране листают историю на полэкрана;
 * остальные клавиши возвращают показ к текущим строкам и уходят в ввод.
 *
 * @param item Нажатие клавиши.
 */
void moka::vt::terminal::on_key(const moka::ps2::virtual_key_item &item)
{
    const bool is_page_up = item.vk == moka::ps2::virtual_key::vk_pageup;
    const bool is_page_down = item.vk == moka::ps2::virtual_key::vk_pagedown;
    if ((is_page_up || is_page_down) && item.shift && !item.ctrl && !item.lalt && !item.ralt)
    {
        const moka::vt::p::guard guard{_lock};
        if (!_screen->is_alternate())
        {
            const int step = std::max(_screen->rows() / 2, 1);
            _screen->scroll_view(is_page_up ? step : -step);
            render();
            return;
        }
    }

    show_current_lines();
    std::array<char, moka::vt::MAX_KEY_SEQUENCE> bytes{};
    const int length = moka::vt::key_sequence(item, bytes);
    if (length == 1 && bytes[0] == moka::vt::ETX && interrupt())
        return;
    push_input(std::string_view{bytes.data(), static_cast<std::size_t>(length)});
}

/**
 * @brief Кладёт байты нажатой клавиши PS/2 в ввод.
 *
 * Если программа не читает ввод и очередь полна, лишние байты отбрасываются:
 * задача клавиатуры не ждёт, а нажатие, которое некому прочесть, не
 * нужно.
 *
 * @param bytes Байты ввода.
 */
void moka::vt::terminal::push_input(std::string_view bytes)
{
    for (const char byte : bytes)
        xQueueSend(_input, &byte, 0);
}

/**
 * @brief Отдаёт мышь PS/2 экрану или отнимает её — как просит программа; мьютекс уже захвачен.
 *
 * Отчёты мыши нужны, если программа просит их в кодировке SGR
 * (moka::vt::screen::mouse_tracking(), moka::vt::screen::is_sgr_mouse()),
 * а вывод включён. Тогда драйвер мыши ведёт её положение по пикселям
 * изображения и сам двигает указатель видеоконтроллера, а состояния
 * кладёт в очередь — её читает задача клавиатуры (poll_mouse()).
 * Состояния, накопившиеся раньше, отбрасываются: в них прежние кнопки и
 * положение.
 */
void moka::vt::terminal::update_mouse()
{
    const bool is_wanted = !_is_suspended && _display.is_on() && _screen
        && _screen->mouse_tracking() != moka::vt::screen::mouse_tracking_mode::off
        && _screen->is_sgr_mouse();
    if (is_wanted == _is_mouse_on)
        return;
    if (!is_wanted)
    {
        detach_mouse();
        return;
    }

    moka::ps2::mouse *const mouse = moka::ps2::ps2_controller::mouse();
    moka::gfx::bitmapped_display_controller *const controller = _display.controller();
    if (!mouse || !controller)
        return;
    mouse->setup_absolute_positioner(_display.canvas().width(), _display.canvas().height(), true,
                                     controller);
    while (mouse->available_status())
        mouse->get_next_status(0);
    _mouse = mouse->status();
    _mouse_column = std::clamp(_mouse.x / _display.font().width(), 0, _screen->columns() - 1);
    _mouse_row = std::clamp(_mouse.y / _display.font().height(), 0, _screen->rows() - 1);
    if (mouse->is_mouse_available())
        controller->set_mouse_cursor(moka::gfx::cursor_name::pointer_shadowed);
    _is_mouse_on = true;
}

/**
 * @brief Отнимает мышь PS/2 у экрана: указатель пропадает, отчётов нет; мьютекс уже захвачен.
 *
 * Очередь состояний мыши освобождается: она нужна, только пока
 * программа просит отчёты.
 */
void moka::vt::terminal::detach_mouse()
{
    if (!_is_mouse_on)
        return;
    _is_mouse_on = false;
    if (moka::gfx::bitmapped_display_controller *const controller = _display.controller())
        controller->set_mouse_cursor(nullptr);
    moka::ps2::ps2_controller::mouse()->terminate_absolute_positioner();
}

/**
 * @brief Переводит накопившиеся состояния мыши PS/2 в отчёты — для задачи клавиатуры.
 */
void moka::vt::terminal::poll_mouse()
{
    const moka::vt::p::guard guard{_lock};
    if (!_is_mouse_on)
        return;
    moka::ps2::mouse *const mouse = moka::ps2::ps2_controller::mouse();
    while (mouse->available_status())
        on_mouse(mouse->get_next_status(0));
}

/**
 * @brief Кладёт в ввод отчёты о том, что изменилось с прошлого состояния мыши; мьютекс уже
 *        захвачен.
 *
 * Как в xterm: нажатие и отпускание кнопки — всегда; движение в другое
 * знакоместо с нажатой кнопкой — если программа просит движение с
 * кнопкой (@c ?1002h) или любое (@c ?1003h), без кнопки — только во
 * втором случае; поворот колеса — по отчёту на шаг, но не больше
 * @c moka::vt::MAX_WHEEL_REPORTS за раз. Shift, Alt и Ctrl клавиатуры
 * PS/2 входят в отчёт признаками.
 *
 * @param status Новое состояние мыши.
 */
void moka::vt::terminal::on_mouse(const moka::ps2::mouse_status &status)
{
    const int column = std::clamp(status.x / _display.font().width(), 0, _screen->columns() - 1);
    const int row = std::clamp(status.y / _display.font().height(), 0, _screen->rows() - 1);
    // Признаки отчёта: 4 — Shift, 8 — Alt, 16 — Ctrl, левая или правая клавиша.
    moka::ps2::keyboard *const keyboard = moka::ps2::ps2_controller::keyboard();
    const auto is_either_down =
        [keyboard](moka::ps2::virtual_key left, moka::ps2::virtual_key right)
    { return keyboard->is_vk_down(left) || keyboard->is_vk_down(right); };
    int modifiers = 0;
    if (is_either_down(moka::ps2::virtual_key::vk_lshift, moka::ps2::virtual_key::vk_rshift))
        modifiers |= 4;
    if (is_either_down(moka::ps2::virtual_key::vk_lalt, moka::ps2::virtual_key::vk_ralt))
        modifiers |= 8;
    if (is_either_down(moka::ps2::virtual_key::vk_lctrl, moka::ps2::virtual_key::vk_rctrl))
        modifiers |= 16;

    // Кнопки по номерам отчёта: 0 — левая, 1 — средняя, 2 — правая.
    const std::array<bool, 3> was_down{_mouse.buttons.left != 0, _mouse.buttons.middle != 0,
                                       _mouse.buttons.right != 0};
    const std::array<bool, 3> is_down{status.buttons.left != 0, status.buttons.middle != 0,
                                      status.buttons.right != 0};
    const moka::vt::screen::mouse_tracking_mode tracking = _screen->mouse_tracking();
    if (column != _mouse_column || row != _mouse_row)
    {
        _mouse_column = column;
        _mouse_row = row;
        int held = 3;
        for (int i = 2; i >= 0; --i)
        {
            if (was_down[static_cast<std::size_t>(i)] && is_down[static_cast<std::size_t>(i)])
                held = i;
        }
        if (tracking == moka::vt::screen::mouse_tracking_mode::motion
            || (tracking == moka::vt::screen::mouse_tracking_mode::drag && held != 3))
            push_mouse_report(held + 32 + modifiers, 'M');
    }
    for (std::size_t i = 0; i < is_down.size(); ++i)
    {
        if (is_down[i] != was_down[i])
            push_mouse_report(static_cast<int>(i) + modifiers, is_down[i] ? 'M' : 'm');
    }
    // Колесо: к себе — больше нуля.
    const int steps =
        std::min(static_cast<int>(std::abs(status.wheel_delta)), moka::vt::MAX_WHEEL_REPORTS);
    for (int i = 0; i < steps; ++i)
        push_mouse_report((status.wheel_delta < 0 ? 64 : 65) + modifiers, 'M');
    _mouse = status;
}

/**
 * @brief Кладёт в ввод отчёт мыши в кодировке SGR: <tt>ESC [ < код ; x ; y M</tt> или @c m.
 * @param code Кнопка и признаки отчёта (moka::vt::input_parser).
 * @param final_byte @c M — нажатие, движение, колесо; @c m — отпускание.
 */
void moka::vt::terminal::push_mouse_report(int code, char final_byte)
{
    std::array<char, 32> report{};
    const int length = std::snprintf(report.data(), report.size(), "\x1b[<%d;%d;%d%c", code,
                                     _mouse_column + 1, _mouse_row + 1, final_byte);
    if (length > 0)
        push_input(std::string_view{report.data(), static_cast<std::size_t>(length)});
}

/**
 * @brief Сбрасывает непрочитанный ввод.
 *
 * Очередь ввода опустошается. Задачи ввода места в ней не ждут, так что
 * байтов, набранных до сброса, у них не копится. Разборщик ввода сбросить
 * отсюда нельзя — им пользуется задача, которая читает, — поэтому разбор
 * заново начнёт read_key().
 */
void moka::vt::terminal::flush_input()
{
    xQueueReset(_input);
    _is_input_flushed = true;
}


/**
 * @brief Захватывает мьютекс, ожидая сколько потребуется.
 * @param mutex Мьютекс.
 */
moka::vt::p::guard::guard(SemaphoreHandle_t mutex)
    : _mutex{mutex}
{
    xSemaphoreTake(_mutex, portMAX_DELAY);
}

/**
 * @brief Освобождает мьютекс.
 */
moka::vt::p::guard::~guard()
{
    xSemaphoreGive(_mutex);
}
