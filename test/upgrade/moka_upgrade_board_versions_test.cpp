/**
 * @file moka_upgrade_board_versions_test.cpp
 * @brief Проверки решения, ставить ли найденную прошивку,
 *        moka::upgrade::board_versions::judge().
 */

#include "moka_upgrade_tests.h"

#include "moka_upgrade_board_versions.h"


/**
 * @brief Проверяет решение, ставить ли найденную прошивку.
 * @param context Счёт проверок.
 */
void moka::upgrade::test::board_versions_tests(moka::test::context &context)
{
    using moka::upgrade::verdict;

    const moka::upgrade::board_versions board{
        .project = "moka", .running = "0.1.1-a3ab0db", .next = "", .failed = ""};

    // Решает номер версии, а коммит — нет.
    context.set_case("judge newer");
    MOKA_CHECK(context, board.judge("moka", "0.1.2-7c41e0b") == verdict::newer);
    MOKA_CHECK(context, board.judge("moka", "0.2.0") == verdict::newer);
    MOKA_CHECK(context, board.judge("moka", "1.0.0-dirty") == verdict::newer);

    context.set_case("judge not newer");
    MOKA_CHECK(context, board.judge("moka", "0.1.1-a3ab0db") == verdict::not_newer);
    MOKA_CHECK(context, board.judge("moka", "0.1.1-5d2f8a1-dirty") == verdict::not_newer);
    MOKA_CHECK(context, board.judge("moka", "0.1.0-044ae64") == verdict::not_newer);
    MOKA_CHECK(context, board.judge("moka", "0.0.9") == verdict::not_newer);

    context.set_case("judge other project");
    MOKA_CHECK(context, board.judge("hello_world", "9.9.9") == verdict::other_project);
    MOKA_CHECK(context, board.judge("", "0.1.2") == verdict::other_project);
    MOKA_CHECK(context, board.judge("Moka", "0.1.2") == verdict::other_project);

    context.set_case("judge unknown version");
    MOKA_CHECK(context, board.judge("moka", "a3ab0db") == verdict::unknown_version);
    MOKA_CHECK(context, board.judge("moka", "") == verdict::unknown_version);
    const moka::upgrade::board_versions odd{
        .project = "moka", .running = "dev", .next = "", .failed = ""};
    MOKA_CHECK(context, odd.judge("moka", "0.1.2") == verdict::unknown_version);

    // Записанная прошивка, которая запустится следующей, не старше
    // найденной — ставить нечего.
    context.set_case("judge written");
    const moka::upgrade::board_versions waiting{
        .project = "moka", .running = "0.1.1-a3ab0db", .next = "0.1.2-7c41e0b", .failed = ""};
    MOKA_CHECK(context, waiting.judge("moka", "0.1.2-7c41e0b") == verdict::written);
    MOKA_CHECK(context, waiting.judge("moka", "0.1.2-1111111") == verdict::written);
    MOKA_CHECK(context, waiting.judge("moka", "0.1.3") == verdict::newer);
    MOKA_CHECK(context, waiting.judge("moka", "0.1.1-a3ab0db") == verdict::not_newer);

    // Не запустившуюся прошивку узнают по всей версии: исправленная сборка
    // с тем же номером из другого коммита проходит.
    context.set_case("judge failed");
    const moka::upgrade::board_versions burnt{
        .project = "moka", .running = "0.1.1-a3ab0db", .next = "", .failed = "0.1.2-7c41e0b"};
    MOKA_CHECK(context, burnt.judge("moka", "0.1.2-7c41e0b") == verdict::failed);
    MOKA_CHECK(context, burnt.judge("moka", "0.1.2-9e0d3c4") == verdict::newer);
    MOKA_CHECK(context, burnt.judge("moka", "0.1.3") == verdict::newer);
}
