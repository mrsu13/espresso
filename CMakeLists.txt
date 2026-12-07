# Обязательная часть проекта ESP-IDF: эти строки должны идти именно
# в таком порядке.
cmake_minimum_required(VERSION 3.22)

# Вся программа — один компонент ESP-IDF, каталог src (src/CMakeLists.txt);
# каталогов main и components в проекте нет. Каталоги компонентов задаются
# до включения project.cmake.
set(EXTRA_COMPONENT_DIRS src)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)

# Версия прошивки — номер из файла VERSION и через дефис коммит git, с
# отметкой -dirty, если в рабочем каталоге есть изменения:
# 0.1.0-d20dad0-dirty. Её показывают сведения о плате, .firmware и
# firmware-update (раздел 7.9 документа об устройстве). Тегов git в ней
# нет: номер — в файле VERSION. Коммит берётся, когда CMake настраивает
# проект: после нового коммита сборка настраивает его заново сама, а
# отметку -dirty обновляет только новая настройка (idf.py reconfigure).
file(READ "${CMAKE_CURRENT_LIST_DIR}/VERSION" moka_version)
string(REGEX REPLACE "[\" \t\r\n]" "" moka_version "${moka_version}")
git_describe(moka_commit "${CMAKE_CURRENT_LIST_DIR}" "--exclude=*")
if(moka_commit MATCHES "NOTFOUND")
    set(PROJECT_VER "${moka_version}")
else()
    set(PROJECT_VER "${moka_version}-${moka_commit}")
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/VERSION")

project(moka)
