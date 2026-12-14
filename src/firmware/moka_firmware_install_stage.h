#pragma once


namespace moka::firmware
{

/** @brief Шаг установки образа, о котором moka::firmware::installer сообщает. */
enum class install_stage
{
    /**
     * @brief Стирание места под образ — сразу, если размер известен; на образ
     *        в 1 МБ уходит несколько секунд.
     */
    erasing,

    /** @brief Запись образа кусками; ход записи сообщает обработчик хода. */
    writing,

    /** @brief Проверка образа целиком: заголовки, контрольные суммы и подпись. */
    checking,
};

}
