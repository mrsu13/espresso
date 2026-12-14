#pragma once


namespace moka::firmware
{

/** @brief Чем кончилась установка образа — moka::firmware::installer::run(). */
enum class install_result
{
    /** @brief Образ записан, проверен вместе с подписью и станет загрузочным. */
    done,

    /** @brief Образ отклонён по его началу: обработчик начала ответил @c false. */
    declined,

    /** @brief В таблице разделов нет слотов прошивки. */
    no_slot,

    /** @brief Образ больше слота. */
    too_big,

    /** @brief Не хватило внутренней ОЗУ на буфер. */
    no_memory,

    /** @brief Источник образа не смог его прочитать. */
    read_failed,

    /** @brief Это не образ прошивки ESP-IDF. */
    not_image,

    /** @brief Образ — прошивка для другого чипа. */
    other_chip,

    /** @brief Не удалось стереть место под образ. */
    erase_failed,

    /** @brief Не удалось записать во флеш-память. */
    write_failed,

    /** @brief Образ кончился раньше, чем сказал его размер. */
    short_image,

    /** @brief Образ не прошёл проверку: неполон, испорчен или подписан другим ключом. */
    check_failed,

    /** @brief Образ проверен, но сделать слот загрузочным не удалось. */
    finish_failed,

    /** @brief Установку отменили: Ctrl+C, K1. */
    cancelled,
};

}
