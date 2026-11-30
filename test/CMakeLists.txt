# Проверки на ПК. Части терминала moka::vt, полноэкранный редактор
# moka::editor и подсветка строки оболочки moka::shell::line_highlighter,
# которые не зависят от ESP-IDF, собираются обычным компилятором вместе с
# наборами проверок из этого каталога; запуск — test/run.sh.
cmake_minimum_required(VERSION 3.20)
project(moka_tests LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS ON)

set(moka_src_dir "${CMAKE_CURRENT_LIST_DIR}/../src")

# Из программы берутся только файлы, не зависящие от ESP-IDF.
add_executable(moka_tests
               main.cpp
               editor/moka_editor_editor_test.cpp
               editor/moka_editor_highlighter_test.cpp
               editor/moka_editor_text_test.cpp
               shell/moka_shell_line_highlighter_test.cpp
               vt/moka_vt_input_parser_test.cpp
               vt/moka_vt_keys_test.cpp
               vt/moka_vt_layout_switch_test.cpp
               vt/moka_vt_line_edit_test.cpp
               vt/moka_vt_line_history_test.cpp
               vt/moka_vt_parser_test.cpp
               vt/moka_vt_scrollback_test.cpp
               vt/moka_vt_screen_test.cpp
               "${moka_src_dir}/editor/moka_editor_editor.cpp"
               "${moka_src_dir}/editor/moka_editor_highlighter.cpp"
               "${moka_src_dir}/editor/moka_editor_text.cpp"
               "${moka_src_dir}/editor/moka_editor_undo_history.cpp"
               "${moka_src_dir}/editor/moka_editor_view.cpp"
               "${moka_src_dir}/shell/moka_shell_line_highlighter.cpp"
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
                           "${CMAKE_CURRENT_LIST_DIR}/editor"
                           "${CMAKE_CURRENT_LIST_DIR}/shell"
                           "${CMAKE_CURRENT_LIST_DIR}/vt"
                           "${moka_src_dir}/3rdparty"
                           "${moka_src_dir}/editor"
                           "${moka_src_dir}/shell"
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

# Предупреждения — ошибки, как в сборке ESP-IDF; выход за границы памяти и
# неопределённое поведение ловят санитайзеры.
target_compile_options(moka_tests PRIVATE
                       -Wall -Wextra -Werror
                       -fsanitize=address,undefined -fno-omit-frame-pointer)
target_link_options(moka_tests PRIVATE -fsanitize=address,undefined)
