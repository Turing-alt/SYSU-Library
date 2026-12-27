cmake_minimum_required(VERSION 3.21)
project(LibraryKiosk LANGUAGES CXX)

find_package(Qt6 REQUIRED COMPONENTS Widgets Sql Network)
# 自助机独立构建，与桌面端共用后端源码。
add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../backend" backend_build)

add_library(kiosk_ui STATIC kiosk_window.cpp kiosk_window.h artwork.cpp artwork.h)
target_link_libraries(kiosk_ui PUBLIC Qt6::Widgets library_backend)
target_compile_features(kiosk_ui PUBLIC cxx_std_17)
add_executable(LibraryKiosk WIN32 main.cpp)
target_link_libraries(LibraryKiosk PRIVATE kiosk_ui)

include("${CMAKE_CURRENT_SOURCE_DIR}/../DesktopRuntime.cmake")
library_desktop_runtime(LibraryKiosk)
