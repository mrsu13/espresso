# Проверки на ПК. Части программы, которые не зависят от ESP-IDF, —
# терминал moka::vt, полноэкранный редактор moka::editor, подсветка строки
# оболочки moka::shell::line_highlighter, строки сведений оболочки
# moka::shell::labelled, сериализация moka::s11n, номера
# версий и решение об обновлении, ключи свойств, журнал moka::log без
# флеш-памяти, местное время часов, — собираются обычным компилятором вместе с наборами
# проверок из этого каталога; запуск — test/run.sh.
cmake_minimum_required(VERSION 3.20)
project(moka_tests LANGUAGES C CXX)

# C++23: moka::s11n отвечает через std::expected. Прошивка собирается как
# C++26 (-std=gnu++26 у ESP-IDF 6.1).
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS ON)

set(moka_src_dir "${CMAKE_CURRENT_LIST_DIR}/../src")

# Из программы берутся только файлы, не зависящие от ESP-IDF.
add_executable(moka_tests
               main.cpp
               clock/moka_clock_local_time_test.cpp
               editor/moka_editor_editor_test.cpp
               editor/moka_editor_highlighter_test.cpp
               editor/moka_editor_text_test.cpp
               firmware/moka_firmware_version_test.cpp
               log/moka_log_printer_test.cpp
               log/moka_log_record_test.cpp
               log/moka_log_render_test.cpp
               log/moka_log_ring_test.cpp
               log/moka_log_tags_test.cpp
               log/moka_log_timeline_test.cpp
               property/moka_property_key_test.cpp
               s11n/moka_s11n_bool_test.cpp
               s11n/moka_s11n_float_test.cpp
               s11n/moka_s11n_integer_test.cpp
               s11n/moka_s11n_string_test.cpp
               shell/moka_shell_labelled_test.cpp
               shell/moka_shell_line_highlighter_test.cpp
               upgrade/moka_upgrade_board_versions_test.cpp
               vt/moka_vt_input_parser_test.cpp
               vt/moka_vt_keys_test.cpp
               vt/moka_vt_layout_switch_test.cpp
               vt/moka_vt_line_edit_test.cpp
               vt/moka_vt_line_history_test.cpp
               vt/moka_vt_parser_test.cpp
               vt/moka_vt_scrollback_test.cpp
               vt/moka_vt_screen_test.cpp
               "${moka_src_dir}/clock/moka_clock_local_time.cpp"
               "${moka_src_dir}/editor/moka_editor_editor.cpp"
               "${moka_src_dir}/editor/moka_editor_highlighter.cpp"
               "${moka_src_dir}/editor/moka_editor_text.cpp"
               "${moka_src_dir}/editor/moka_editor_undo_history.cpp"
               "${moka_src_dir}/editor/moka_editor_view.cpp"
               "${moka_src_dir}/firmware/moka_firmware_version.cpp"
               "${moka_src_dir}/log/moka_log_crc32.cpp"
               "${moka_src_dir}/log/moka_log_printer.cpp"
               "${moka_src_dir}/log/moka_log_record.cpp"
               "${moka_src_dir}/log/moka_log_render_message.cpp"
               "${moka_src_dir}/log/moka_log_ring.cpp"
               "${moka_src_dir}/log/moka_log_sector_header.cpp"
               "${moka_src_dir}/log/moka_log_tags.cpp"
               "${moka_src_dir}/log/moka_log_timeline.cpp"
               "${moka_src_dir}/log/moka_log_value_writer.cpp"
               "${moka_src_dir}/property/moka_property_key.cpp"
               "${moka_src_dir}/s11n/moka_s11n_bool.cpp"
               "${moka_src_dir}/s11n/moka_s11n_float.cpp"
               "${moka_src_dir}/s11n/moka_s11n_string.cpp"
               "${moka_src_dir}/shell/moka_shell_labelled.cpp"
               "${moka_src_dir}/shell/moka_shell_line_highlighter.cpp"
               "${moka_src_dir}/upgrade/moka_upgrade_board_versions.cpp"
               "${moka_src_dir}/vt/moka_vt_command.cpp"
               "${moka_src_dir}/vt/moka_vt_input_parser.cpp"
               "${moka_src_dir}/vt/moka_vt_keys.cpp"
               "${moka_src_dir}/vt/moka_vt_layout_switch.cpp"
               "${moka_src_dir}/vt/moka_vt_line_edit.cpp"
               "${moka_src_dir}/vt/moka_vt_line_history.cpp"
               "${moka_src_dir}/vt/moka_vt_parser.cpp"
               "${moka_src_dir}/vt/moka_vt_screen.cpp"
               "${moka_src_dir}/vt/moka_vt_scrollback.cpp"
               "${moka_src_dir}/vt/moka_vt_style.cpp"
               "${moka_src_dir}/vt/moka_vt_utf8.cpp")

target_include_directories(moka_tests PRIVATE
                           "${CMAKE_CURRENT_LIST_DIR}"
                           "${CMAKE_CURRENT_LIST_DIR}/clock"
                           "${CMAKE_CURRENT_LIST_DIR}/editor"
                           "${CMAKE_CURRENT_LIST_DIR}/firmware"
                           "${CMAKE_CURRENT_LIST_DIR}/log"
                           "${CMAKE_CURRENT_LIST_DIR}/property"
                           "${CMAKE_CURRENT_LIST_DIR}/s11n"
                           "${CMAKE_CURRENT_LIST_DIR}/shell"
                           "${CMAKE_CURRENT_LIST_DIR}/upgrade"
                           "${CMAKE_CURRENT_LIST_DIR}/vt"
                           "${moka_src_dir}/3rdparty"
                           "${moka_src_dir}/clock"
                           "${moka_src_dir}/editor"
                           "${moka_src_dir}/firmware"
                           "${moka_src_dir}/log"
                           "${moka_src_dir}/property"
                           "${moka_src_dir}/s11n"
                           "${moka_src_dir}/shell"
                           "${moka_src_dir}/upgrade"
                           "${moka_src_dir}/vt"
                           "${moka_src_dir}/ps2"
                           "${moka_src_dir}/tools")

# Подсветке синтаксиса в редакторе нужен разбор текста ff (ff_scan()), а
# проверкам — его словарь: ff собирается своим CMakeLists.txt, как в
# прошивке, но с параметрами ПК по умолчанию. Главный заголовок ff — по
# пути от src/3rdparty (<ff/src/ff.h>), как в прошивке.
set(FF_BUILD_SHARED OFF CACHE BOOL "ff: только статическая библиотека." FORCE)
add_subdirectory("${moka_src_dir}/3rdparty/ff" ff)
target_link_libraries(moka_tests PRIVATE ff::ff)

# Сериализации moka::s11n нужна yyjson — с теми же параметрами, что в
# прошивке (src/CMakeLists.txt): без своего перевода вещественных чисел и
# без расширений JSON5. Параметры видны и проверкам: от них зависит, как
# пишутся числа. Чужой код собирается отдельной библиотекой, без -Werror.
add_library(moka_yyjson STATIC "${moka_src_dir}/3rdparty/yyjson/yyjson.c")
target_include_directories(moka_yyjson PUBLIC "${moka_src_dir}/3rdparty/yyjson")
target_compile_definitions(moka_yyjson PUBLIC YYJSON_DISABLE_FAST_FP_CONV=1
                                              YYJSON_DISABLE_NON_STANDARD=1)
target_link_libraries(moka_tests PRIVATE moka_yyjson)

# Предупреждения — ошибки, как в сборке ESP-IDF; выход за границы памяти и
# неопределённое поведение ловят санитайзеры.
target_compile_options(moka_tests PRIVATE
                       -Wall -Wextra -Werror
                       -fsanitize=address,undefined -fno-omit-frame-pointer)
target_link_options(moka_tests PRIVATE -fsanitize=address,undefined)
