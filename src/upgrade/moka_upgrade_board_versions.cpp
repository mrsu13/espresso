/**
 * @file moka_upgrade_board_versions.h
 * @brief Объявление версий прошивки на плате moka::upgrade::board_versions.
 */

/**
 * @file moka_upgrade_board_versions.cpp
 * @brief Версии прошивки на плате и решение, ставить ли найденную.
 */

#include "moka_upgrade_board_versions.h"

#include "moka_firmware_version.h"

#include <optional>


/**
 * @struct moka::upgrade::board_versions
 * @brief Версии прошивки на плате: работающая, записанная и та, что не
 *        запустилась, — по ним judge() решает, ставить ли прошивку,
 *        найденную по адресу обновлений.
 *
 * Версии на плате читает moka::upgrade::service::board(), а здесь только
 * сравнение: его проверяют на ПК.
 */


// Открытые

/**
 * @brief Решает, ставить ли прошивку, найденную по адресу обновлений.
 *
 * Прошивка должна быть того же проекта, и номер её версии
 * (moka::firmware::version) должен быть больше, чем у работающей. Если
 * записанная прошивка, которая запустится следующей, не старше найденной,
 * ставить нечего. Прошивку, которая уже не запустилась на этой плате, не
 * ставят снова: иначе каждая проверка возвращала бы плату к ней. Её
 * узнают по всей версии, с коммитом, а не по номеру: исправленная сборка
 * с тем же номером, но из другого коммита, пройдёт.
 *
 * @param project Имя проекта найденной прошивки.
 * @param version Версия найденной прошивки.
 * @return Что с ней делать.
 */
moka::upgrade::verdict moka::upgrade::board_versions::judge(std::string_view project,
                                                           std::string_view version) const
{
    if (project != this->project)
        return moka::upgrade::verdict::other_project;

    const std::optional<moka::firmware::version> offered = moka::firmware::version::parse(version);
    const std::optional<moka::firmware::version> current = moka::firmware::version::parse(running);
    if (!offered || !current)
        return moka::upgrade::verdict::unknown_version;
    if (*offered <= *current)
        return moka::upgrade::verdict::not_newer;

    const std::optional<moka::firmware::version> written = moka::firmware::version::parse(next);
    if (written && *offered <= *written)
        return moka::upgrade::verdict::written;
    if (!failed.empty() && version == failed)
        return moka::upgrade::verdict::failed;
    return moka::upgrade::verdict::newer;
}
