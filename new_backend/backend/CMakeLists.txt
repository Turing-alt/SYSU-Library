cmake_minimum_required(VERSION 3.21)
project(LibraryBackend LANGUAGES CXX)
find_package(Qt6 REQUIRED COMPONENTS Core Sql Network)
add_library(library_backend STATIC
    01_connection_login.cpp
    02_catalog.cpp
    03_recommendations.cpp
    04_catalog_management.cpp
    05_reservation_maintenance.cpp
    06_shelving.cpp
    07_reservations.cpp
    08_waitlist.cpp
    09_loans.cpp
    10_kiosk_loan.cpp
    11_kiosk_return.cpp
    12_circulation_desk.cpp
    13_counter.cpp
    14_my_loans.cpp
    15_purchase_requests.cpp
    16_messages.cpp
    16_announcements.cpp
    17_loan_reports.cpp
    18_renewal_reminders.cpp
    19_readers.cpp
)
target_compile_features(library_backend PUBLIC cxx_std_17)
target_include_directories(library_backend PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(library_backend PUBLIC Qt6::Core Qt6::Sql PRIVATE Qt6::Network)
