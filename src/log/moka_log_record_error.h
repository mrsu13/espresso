#pragma once


namespace moka::log
{

/** @brief Почему из байтов не прочиталась запись (moka::log::record::decode()). */
enum class record_error
{
    /** @brief Стёртая флеш-память: записей дальше нет. */
    erased,

    /**
     * @brief Запись испорчена: длина не та или сумма не сходится — например,
     *        запись оборвало пропадание питания.
     */
    corrupt,
};

}
