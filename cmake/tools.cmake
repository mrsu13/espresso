# Макросы, которые составляют списки каталогов компонента ESP-IDF по
# дереву файлов, и проверка sdkconfig. Списки строятся, когда CMake
# настраивает проект, поэтому после добавления файлов нужно выполнить
# idf.py reconfigure.

# moka_is_excluded(path result [exclude ...]): result — TRUE, если path —
# один из каталогов exclude или лежит внутри него.
function(moka_is_excluded path result)
    set(${result} FALSE PARENT_SCOPE)
    foreach(excluded ${ARGN})
        string(FIND "${path}/" "${excluded}/" position)
        if(position EQUAL 0)
            set(${result} TRUE PARENT_SCOPE)
            return()
        endif()
    endforeach()
endfunction()

# moka_inc_dirs(root return_list [exclude ...]): каталог root и все его
# непустые подкаталоги, кроме каталогов exclude и всего, что внутри них, —
# для параметра INCLUDE_DIRS.
macro(moka_inc_dirs root return_list)
    unset(file_list)
    unset(dir_list)
    file(
        GLOB_RECURSE file_list
        LIST_DIRECTORIES true
        "${root}/*"
    )
    foreach (file_path ${file_list})
        get_filename_component(dir_path ${file_path} DIRECTORY)
        moka_is_excluded("${dir_path}" is_excluded ${ARGN})
        if(NOT is_excluded)
            set(dir_list ${dir_list} ${dir_path})
        endif()
    endforeach()
    list(REMOVE_DUPLICATES dir_list)
    set(${return_list} ${dir_list})
endmacro()

# moka_src_dirs(root return_list [exclude ...]): каталоги внутри root, в
# которых есть файлы .c, .cpp или .cxx, кроме каталогов exclude и всего,
# что внутри них, — для параметра SRC_DIRS.
macro(moka_src_dirs root return_list)
    unset(file_list)
    unset(dir_list)
    file(
        GLOB_RECURSE file_list
        LIST_DIRECTORIES false
        "${root}/*"
    )
    foreach (file_path ${file_list})
        get_filename_component(ext ${file_path} LAST_EXT)
        if(ext STREQUAL ".c" OR ext STREQUAL ".cpp" OR ext STREQUAL ".cxx")
            get_filename_component(dir_path ${file_path} DIRECTORY)
            moka_is_excluded("${dir_path}" is_excluded ${ARGN})
            if(NOT is_excluded)
                set(dir_list ${dir_list} ${dir_path})
            endif()
        endif()
    endforeach()
    list(REMOVE_DUPLICATES dir_list)
    set(${return_list} ${dir_list})
endmacro()

# moka_check_sdkconfig(): сверяет каждую настройку sdkconfig.defaults с той,
# с которой идёт сборка, и останавливает сборку, если они расходятся.
#
# sdkconfig ESP-IDF собирает из sdkconfig.defaults, а потом дописывает в
# него только настройки, которых в нём нет: значение, которое в sdkconfig
# уже есть, новый sdkconfig.defaults не меняет. Если sdkconfig.defaults
# поменял настройку после того, как появился sdkconfig, сборка шла бы со
# старым значением: так прошивка однажды осталась без кучи PSRAM — со
# значением CONFIG_SPIRAM_USE_MEMMAP из настроек 2026-12-02, — и Форту не
# хватило памяти. Читаются те же файлы, что берёт ESP-IDF: список
# SDKCONFIG_DEFAULTS и файлы для цели, <файл>.esp32. Настройки, которых
# среди значений CONFIG_ нет, — их скрывает зависимость — на сборку не
# влияют и пропускаются.
function(moka_check_sdkconfig)
    idf_build_get_property(defaults_files SDKCONFIG_DEFAULTS)
    idf_build_get_property(sdkconfig SDKCONFIG)
    idf_build_get_property(target IDF_TARGET)
    set(files "")
    foreach(file ${defaults_files})
        list(APPEND files "${file}")
        if(EXISTS "${file}.${target}")
            list(APPEND files "${file}.${target}")
        endif()
    endforeach()

    set(mismatches "")
    foreach(file ${files})
        get_filename_component(file_name "${file}" NAME)
        file(STRINGS "${file}" lines REGEX "^CONFIG_[A-Za-z0-9_]+=")
        foreach(line ${lines})
            string(REGEX MATCH "^(CONFIG_[A-Za-z0-9_]+)=(.*)$" match "${line}")
            set(name "${CMAKE_MATCH_1}")
            set(value "${CMAKE_MATCH_2}")
            if(NOT DEFINED ${name})
                continue()
            endif()
            # В значениях CONFIG_ выключенная настройка — пустая строка, а
            # строка — без кавычек.
            if(value STREQUAL "n")
                set(expected "")
            elseif(value MATCHES "^\"(.*)\"$")
                set(expected "${CMAKE_MATCH_1}")
            else()
                set(expected "${value}")
            endif()
            if(NOT "${${name}}" STREQUAL "${expected}")
                set(actual "${${name}}")
                if(actual STREQUAL "")
                    set(actual "n")
                endif()
                list(APPEND mismatches "  ${name}: ${value} in ${file_name}, ${actual} in sdkconfig")
            endif()
        endforeach()
    endforeach()

    if(mismatches)
        list(JOIN mismatches "\n" mismatch_text)
        message(FATAL_ERROR
                "sdkconfig differs from sdkconfig.defaults:\n${mismatch_text}\n"
                "ESP-IDF fills in sdkconfig.defaults only for the settings sdkconfig lacks, so "
                "an sdkconfig made before sdkconfig.defaults changed keeps its old values. Move "
                "${sdkconfig} away, for example to sdkconfig.old, and build again: the new one "
                "is made from sdkconfig.defaults. To change a setting that sdkconfig.defaults "
                "sets, edit sdkconfig.defaults.")
    endif()
endfunction()
