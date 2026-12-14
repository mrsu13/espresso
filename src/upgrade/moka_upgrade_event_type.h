#pragma once


namespace moka::upgrade
{

/** @brief О чём сообщает фоновая проверка обновлений — moka::upgrade::event. */
enum class event_type
{
    /**
     * @brief Нашлась прошивка новее работающей, а автоматическое обновление
     *        выключено (@c upgrade.auto.enabled): она только доступна.
     */
    available,

    /** @brief Новая прошивка записана и проверена; она запустится при перезапуске. */
    installed,

    /** @brief Новую прошивку поставить не удалось; работающая осталась прежней. */
    failed,
};

}
