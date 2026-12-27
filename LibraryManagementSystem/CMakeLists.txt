cmake_minimum_required(VERSION 3.21)
project(LibraryManagementSystem LANGUAGES CXX)

find_package(Qt6 REQUIRED COMPONENTS Widgets Sql Network QuickWidgets QuickControls2)
set(CMAKE_AUTOMOC ON)

add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../backend" backend_build)

qt_add_executable(LibraryDesk WIN32
    src/main.cpp
    src/main_window.cpp
    src/library_shell.cpp
    src/reader_scene.cpp
    src/staff_scene.cpp
    src/reader_scene.h
    src/particle_layer.cpp
    src/library_visuals.cpp
    src/catalog_management.cpp
    src/reader_management.cpp
    src/main_window.h
)
target_compile_features(LibraryDesk PRIVATE cxx_std_17)
if(MINGW AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    # Generated Qt Quick cache files can exceed the standard COFF section count.
    set_property(SOURCE "${CMAKE_CURRENT_BINARY_DIR}/.rcc/qmlcache/LibraryDesk_src_qml_Reader_qml.cpp"
                 APPEND PROPERTY COMPILE_OPTIONS "-Wa,-mbig-obj")
endif()
target_link_libraries(LibraryDesk PRIVATE Qt6::Widgets Qt6::QuickWidgets Qt6::QuickControls2 library_backend)
include("${CMAKE_CURRENT_SOURCE_DIR}/../DesktopRuntime.cmake")
library_desktop_runtime(LibraryDesk)
qt_policy(SET QTP0004 NEW)
# Dynamic Qt kit. Avoid qmlimportscanner misreading Windows paths with Chinese characters.
qt_add_qml_module(LibraryDesk URI LibraryReader VERSION 1.0 NO_IMPORT_SCAN
    RESOURCE_PREFIX /qt/qml
    QML_FILES src/qml/Reader.qml src/qml/Staff.qml)
if(WIN32)
    target_include_directories(LibraryDesk PRIVATE vendor/webview2)
    target_link_libraries(LibraryDesk PRIVATE ole32)
    add_custom_command(TARGET LibraryDesk POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/vendor/webview2/WebView2Loader.dll" "$<TARGET_FILE_DIR:LibraryDesk>"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/resources/particles" "$<TARGET_FILE_DIR:LibraryDesk>/particles"
        VERBATIM)
endif()
