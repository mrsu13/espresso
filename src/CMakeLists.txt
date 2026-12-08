# Вся программа — один компонент ESP-IDF: каталог src со всеми
# подкаталогами, в том числе сторонние библиотеки (3rdparty); таблицы
# шрифта строятся при сборке (ниже). Каталоги заголовков и исходников
# собираются по дереву файлов макросами из cmake/tools.cmake, когда CMake
# настраивает проект; новые файлы подхватываются после idf.py
# reconfigure. Движок ff (3rdparty/ff) в списки не входит: в его дереве
# есть тесты, примеры и свои сторонние библиотеки, а собирается он своим
# CMakeLists.txt (ниже).
include("${CMAKE_CURRENT_LIST_DIR}/../cmake/tools.cmake")

set(moka_ff_dir "${CMAKE_CURRENT_LIST_DIR}/3rdparty/ff")
moka_inc_dirs("${CMAKE_CURRENT_LIST_DIR}" moka_inc_dir_list "${moka_ff_dir}")
moka_src_dirs("${CMAKE_CURRENT_LIST_DIR}" moka_src_dir_list "${moka_ff_dir}")

# Компоненты ESP-IDF, которыми пользуется программа. Каталога main в
# проекте нет, поэтому ESP-IDF не подключает их сам.
idf_component_register(INCLUDE_DIRS ${moka_inc_dir_list}
                       SRC_DIRS ${moka_src_dir_list}
                       PRIV_REQUIRES app_update
                                     bootloader_support
                                     efuse
                                     esp_app_format
                                     esp_driver_gpio
                                     esp_driver_sdm
                                     esp_driver_sdspi
                                     esp_driver_spi
                                     esp_driver_uart
                                     esp_event
                                     esp_http_client
                                     esp_netif
                                     esp_partition
                                     esp_psram
                                     esp_timer
                                     esp_wifi
                                     fatfs
                                     nvs_flash
                                     sdmmc
                                     spi_flash
                                     ulp)

# Отладочный вывод: вызовы ESP_LOGD компилируются при любом значении
# CONFIG_LOG_MAXIMUM_LEVEL, а включает их во время работы app/moka_app.cpp —
# в сборках с проверками (без NDEBUG).
target_compile_definitions(${COMPONENT_LIB} PRIVATE LOG_LOCAL_LEVEL=ESP_LOG_DEBUG)

# Движок ff — подмодуль git; собирается своим CMakeLists.txt как
# подпроект, статической библиотекой ff::ff (раздел 7.1 документа об
# устройстве). Параметры ff задаются через кэш до add_subdirectory(): ff
# объявляет их через option(), а значение из кэша сильнее значения по
# умолчанию. Заголовок ff.h есть и у FatFs, поэтому программа включает
# главный заголовок ff как <ff/src/ff.h> — по пути от каталога
# 3rdparty, который есть среди путей заголовков компонента.
set(FF_32BIT ON CACHE BOOL "ff: 32-разрядные ячейки и вещественные числа одинарной точности." FORCE)
set(FF_SAFE_MEM OFF CACHE BOOL "ff: без проверки адресов — как в настоящем ретрокомпьютере." FORCE)
set(FF_R_TRUSTED ON CACHE BOOL "ff: без лишних проверок стека возвратов в циклах — на 5 % быстрее." FORCE)
set(FF_WITH_SYSTEM OFF CACHE BOOL "ff: без слова system — на плате ему нечего запускать." FORCE)
set(FF_WITH_FILES ON CACHE BOOL "ff: файловые слова и load — для файлов на SD-карте." FORCE)
set(FF_WITH_TR ON CACHE BOOL "ff: тексты ff на русском и английском." FORCE)
set(FF_VT_COLORS ON CACHE BOOL "ff: справка man с жирными заголовками и именами — терминал понимает SGR." FORCE)
set(FF_PAD_INIT_SIZE 2048 CACHE STRING "ff: кусок временной области строк — 2 КБ: 32 КБ были бы половиной памяти Форта." FORCE)
set(FF_DICT_ARENA_SLAB 4096 CACHE STRING "ff: кусок памяти слов — 4 КБ: кусок в 64 КБ занял бы всю память Форта, и одним куском его в куче нет." FORCE)
set(FF_EVAL_DEPTH 16 CACHE STRING "ff: не больше 16 вычислений разом — evaluate и load на стеке оболочки; дальше ff даёт ошибку −5." FORCE)
set(FF_BUILD_SHARED OFF CACHE BOOL "ff: только статическая библиотека." FORCE)
add_subdirectory("${moka_ff_dir}" ff)
target_link_libraries(${COMPONENT_LIB} PRIVATE ff::ff)

# Таблицы шрифта терминала, moka::terminal_font, строит при сборке
# сценарий misc/fonts/ttf2font.py из шрифта консоли
# misc/fonts/Uni2-Terminus18x10.psf.gz — в каталог сборки, в git их нет.
# Сценарий запускает Python ESP-IDF: шрифту консоли хватает стандартной
# библиотеки. Таблицы строятся заново, когда меняется шрифт или сценарий.
idf_build_get_property(moka_python PYTHON)
set(moka_font_dir "${CMAKE_CURRENT_BINARY_DIR}/fonts")
get_filename_component(moka_font_psf "${CMAKE_CURRENT_LIST_DIR}/../misc/fonts/Uni2-Terminus18x10.psf.gz"
                       ABSOLUTE)
get_filename_component(moka_font_script "${CMAKE_CURRENT_LIST_DIR}/../misc/fonts/ttf2font.py" ABSOLUTE)
add_custom_command(
    OUTPUT "${moka_font_dir}/moka_terminal_font.h" "${moka_font_dir}/moka_terminal_font.cpp"
    COMMAND "${moka_python}" "${moka_font_script}" --psf "${moka_font_psf}"
            --name moka_terminal_font --namespace moka::terminal_font --output "${moka_font_dir}"
    DEPENDS "${moka_font_script}" "${moka_font_psf}"
    COMMENT "Building the terminal font tables moka_terminal_font"
    VERBATIM)
target_sources(${COMPONENT_LIB} PRIVATE "${moka_font_dir}/moka_terminal_font.h"
                                        "${moka_font_dir}/moka_terminal_font.cpp")
target_include_directories(${COMPONENT_LIB} PRIVATE "${moka_font_dir}")

# Код, полученный из FabGL (gfx, vga, ps2, sound и в tools — moka_tools,
# moka_core_usage, moka_current_video_mode), отлажен с оптимизацией по
# размеру (-Os), как в ядре Arduino и в порте FabGL; самые нагруженные
# файлы к тому же сами включают -O2 или -O3.
# Обработчики прерываний видеовывода должны успевать подготовить строки к
# выводу, поэтому этот код собирается с -Os и при отладочной сборке
# проекта (-Og).
file(GLOB moka_size_optimized_sources
     "${CMAKE_CURRENT_LIST_DIR}/gfx/*.cpp"
     "${CMAKE_CURRENT_LIST_DIR}/vga/*.cpp"
     "${CMAKE_CURRENT_LIST_DIR}/ps2/*.cpp"
     "${CMAKE_CURRENT_LIST_DIR}/sound/*.cpp"
     "${CMAKE_CURRENT_LIST_DIR}/tools/moka_core_usage.cpp"
     "${CMAKE_CURRENT_LIST_DIR}/tools/moka_current_video_mode.cpp"
     "${CMAKE_CURRENT_LIST_DIR}/tools/moka_tools.cpp")
set_source_files_properties(${moka_size_optimized_sources} PROPERTIES COMPILE_OPTIONS -Os)

# yyjson собирается без двух частей, которые не нужны настройкам
# moka::config (раздел 10 документа об устройстве):
# - YYJSON_DISABLE_FAST_FP_CONV — без своего перевода вещественных чисел:
#   с ним чтение одного значения занимало 3,2 КБ стека — почти весь стек
#   главной задачи (3,5 КБ), в которой программа запускается, — а без
#   него 0,7 КБ, и код меньше почти на 90 КБ. Числа переводят strtod() и
#   snprintf() библиотеки C, и float пишется девятью значащими цифрами:
#   0.1 — как 0.100000001;
# - YYJSON_DISABLE_NON_STANDARD — без расширений JSON5 (комментарии, NaN,
#   одинарные кавычки): настройки пишет сама программа. Ещё 20 КБ.
# Макросы нужны и yyjson.c, и всем, кто включает yyjson.h, поэтому они
# заданы всему компоненту.
target_compile_definitions(${COMPONENT_LIB} PRIVATE YYJSON_DISABLE_FAST_FP_CONV=1
                                                    YYJSON_DISABLE_NON_STANDARD=1)

# yyjson собирается с оптимизацией по размеру (-Os) и при отладочной сборке
# проекта (-Og): так он ещё на 10 КБ меньше. При -Og GCC 15 даёт на нём
# ложные предупреждения -Wmaybe-uninitialized (проверено на версиях 0.9.0
# и 0.13.0), а ESP-IDF собирает с -Werror, то есть считает их ошибками;
# при -Os их нет, но выключены они и на случай сборки без -Os.
set_source_files_properties("${CMAKE_CURRENT_LIST_DIR}/3rdparty/yyjson/yyjson.c"
                            PROPERTIES COMPILE_OPTIONS "-Os;-Wno-maybe-uninitialized")
