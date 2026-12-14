#pragma once

#include "moka_button.h"
#include "moka_clock_service.h"
#include "moka_sdcard.h"
#include "moka_shell_forth.h"
#include "moka_upgrade_service.h"
#include "moka_vt_terminal.h"
#include "moka_wifi_station.h"

#include <cstdint>


namespace moka
{

class app
{

public:

    app();
    ~app();

    void dispatch();
    void exec();

private:

    void hello();
    void report_rollback();
    bool is_reset_requested();

    /** @brief Карта памяти: монтируется при запуске, если вставлена; на ней лежит файл истории строк. */
    sd_card _sd_card;

    /** @brief Кнопка K1 (GPIO36), единственная пользовательская кнопка платы. */
    button _button;

    /** @brief Терминал: монитор VGA, клавиатура PS/2 и UART0. */
    moka::vt::terminal _terminal;

    /** @brief Станция Wi-Fi: при запуске подключается к сети из свойств, если она задана. */
    moka::wifi::station _wifi;

    /** @brief Фоновая проверка обновлений прошивки: пока Wi-Fi подключён. */
    moka::upgrade::service _upgrade;

    /** @brief Часы: время от серверов времени, когда Wi-Fi подключён, и часовой пояс. */
    moka::clock::service _clock;

    /** @brief Оболочка Форта на терминале. */
    moka::shell::forth _shell;

    /** @brief Когда нажали K1, мкс от запуска: по нему нажатие становится долгим. */
    std::int64_t _press_start_us;

    /**
     * @brief Ждёт ли нажатие K1, пока станет ясно, короткое оно или долгое.
     *
     * Нажатие, которое досталось проверке платы, и долгое нажатие, уже
     * выполненное, не ждут.
     */
    bool _is_press_pending;
};

}
