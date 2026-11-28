# Built only inside the test VM by tests/vm/desktop.sh (needs KIO, which Anchorage itself doesn't).
cmake_minimum_required(VERSION 3.22)
project(desktop_probe LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
find_package(Qt6 REQUIRED COMPONENTS Widgets)
find_package(KF6KIO REQUIRED)
find_package(KF6Solid REQUIRED)
add_executable(desktop_probe probe.cpp)
target_link_libraries(desktop_probe Qt6::Widgets KF6::KIOWidgets KF6::KIOCore KF6::Solid)
