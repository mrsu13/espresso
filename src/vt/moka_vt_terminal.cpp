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
#include <cassert>
#include <cstddef>
#include <cstdio>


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
    , _interrupt_handler{nullptr}
    , _uart_task{nullptr}
    , _previous_log{nullptr}
    , _log_line{}
    , _is_suspended{false}
    , _is_cursor_on{true}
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
 * Включает видеорежим @c moka::vt::DEFAULT_MODE, контроллер PS/2 (клавиатура
 * на порту 0, раскладка US), драйвер UART0, задачи ввода, мигание курсора
 * и вывод журнала ESP-IDF через терминал. Без чего терминал работать не
 * может, проверяется @c ESP_ERROR_CHECK.
 */
void moka::vt::terminal::begin()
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
    set_mode(moka::vt::DEFAULT_MODE);

    moka::ps2::ps2_controller::begin(moka::ps2::ps2_preset::keyboard_port_0_mouse_port_1);
    moka::ps2::ps2_controller::keyboard()->set_layout(&moka::ps2::US_LAYOUT);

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
 * @brief Читает событие клавиатуры: знак или особую клавишу.
 *
 * Байты ввода собирает разборщик moka::vt::input_parser, так что знак UTF-8
 * или последовательность особой клавиши — одно событие (раздел 6.3
 * документа об устройстве). Продолжения начатой последовательности метод
 * ждёт не дольше @c moka::vt::ESCAPE_TIME_OUT_MS: ESC без продолжения —
 * клавиша Esc. Поэтому ждать он может и дольше @p time_out_ms. Событие,
 * начатое до сброса ввода (interrupt()), отбрасывается. События читает
 * одна задача; байты read() между вызовами read_key() читать можно.
 *
 * @param time_out_ms Сколько ждать первого байта, мс; меньше 0 — сколько потребуется.
 * @return Событие или ничего, если время вышло.
 */
std::optional<moka::vt::key_event> moka::vt::terminal::read_key(int time_out_ms)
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
                return key;
            continue;
        }
        if (const std::optional<moka::vt::key_event> key =
                _input_parser.feed(static_cast<std::uint8_t>(byte)))
            return key;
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
 * секунд. Сам терминал мышью не пользуется: она нужна проверке платы, а
 * позже — полноэкранному редактору.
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
 * Включает видеорежим терминала и рисует экран целиком по модели экрана —
 * с тем, что было выведено за время приостановки. Если буфер кадра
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
        start_display(_mode);
        _is_suspended = false;
        _is_cursor_on = true;
        start_screen();
        xTimerStart(_blink_timer, portMAX_DELAY);
    }
    xTaskNotifyGive(_keyboard_task);
}


// Закрытые

/**
 * @brief Задача клавиатуры: переводит нажатия клавиш PS/2 в байты ввода.
 *
 * Клавишу задача ждёт не дольше @c moka::vt::KEYBOARD_WAIT_MS, а затем
 * проверяет, не приостановлен ли терминал. Если приостановлен, она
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
        if (keyboard->get_next_virtual_key(&item, moka::vt::KEYBOARD_WAIT_MS) && item.down)
            terminal.on_key(item);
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
 * Если буфер кадра не вместил и строки знаков, включается видеорежим
 * @c moka::vt::DEFAULT_MODE, с которым терминал запускается: прежде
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
 * заменяется на CR LF. Курсор на время вывода показывается.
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
