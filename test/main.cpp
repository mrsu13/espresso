/**
 * @file main.cpp
 * @brief Точка входа проверок на ПК: запускает все наборы и сообщает итог.
 */

#include "moka_clock_tests.h"
#include "moka_editor_tests.h"
#include "moka_firmware_tests.h"
#include "moka_log_tests.h"
#include "moka_property_tests.h"
#include "moka_s11n_tests.h"
#include "moka_shell_tests.h"
#include "moka_test.h"
#include "moka_upgrade_tests.h"
#include "moka_vt_tests.h"

#include <cstdio>


/**
 * @brief Запускает все наборы проверок.
 * @return 0, если все проверки прошли, иначе 1.
 */
int main()
{
    moka::test::context context;
    moka::vt::test::keys_tests(context);
    moka::vt::test::layout_switch_tests(context);
    moka::vt::test::parser_tests(context);
    moka::vt::test::scrollback_tests(context);
    moka::vt::test::screen_tests(context);
    moka::vt::test::input_parser_tests(context);
    moka::vt::test::utf8_tests(context);
    moka::vt::test::line_history_tests(context);
    moka::vt::test::line_edit_tests(context);
    moka::editor::test::text_tests(context);
    moka::editor::test::undo_history_tests(context);
    moka::editor::test::highlighter_tests(context);
    moka::editor::test::editor_tests(context);
    moka::shell::test::line_highlighter_tests(context);
    moka::shell::test::labelled_tests(context);
    moka::test::s11n_integer_tests(context);
    moka::test::s11n_float_tests(context);
    moka::test::s11n_bool_tests(context);
    moka::test::s11n_string_tests(context);
    moka::test::property_key_tests(context);
    moka::firmware::test::version_tests(context);
    moka::upgrade::test::board_versions_tests(context);
    moka::log::test::record_tests(context);
    moka::log::test::render_tests(context);
    moka::log::test::ring_tests(context);
    moka::log::test::tags_tests(context);
    moka::log::test::timeline_tests(context);
    moka::log::test::printer_tests(context);
    moka::clock::test::local_time_tests(context);
    std::printf("%d checks, %d failed.\n", context.checks(), context.failures());
    return context.failures() == 0 ? 0 : 1;
}
