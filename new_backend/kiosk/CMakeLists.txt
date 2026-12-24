cmake_minimum_required(VERSION 3.21)
project(LibraryKiosk LANGUAGES CXX)

find_package(Qt6 REQUIRED COMPONENTS Widgets Sql)
# 后端仍然可以单独构建。这里直接链接它的静态库，不复制业务代码。
if(NOT TARGET library_backend)
    add_subdirectory(../backend backend)
endif()

add_library(kiosk_ui STATIC kiosk_window.cpp kiosk_window.h artwork.cpp artwork.h)
target_link_libraries(kiosk_ui PUBLIC Qt6::Widgets library_backend)
target_compile_features(kiosk_ui PUBLIC cxx_std_17)
add_executable(LibraryKiosk WIN32 main.cpp)
target_link_libraries(LibraryKiosk PRIVATE kiosk_ui)

# The kiosk can also be built on its own, without LibraryDesk's deployment step.
if(WIN32)
    set(kiosk_runtime "${CMAKE_CURRENT_SOURCE_DIR}/dist")
    add_custom_command(TARGET LibraryKiosk POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:LibraryKiosk>/sqldrivers"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${kiosk_runtime}/sqldrivers/qsqlmysql.dll"
            "$<TARGET_FILE_DIR:LibraryKiosk>/sqldrivers/qsqlmysql.dll"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${kiosk_runtime}/libmysql.dll"
            "${kiosk_runtime}/libssl-1_1-x64.dll"
            "${kiosk_runtime}/libcrypto-1_1-x64.dll"
            "$<TARGET_FILE_DIR:LibraryKiosk>"
        VERBATIM)
endif()
