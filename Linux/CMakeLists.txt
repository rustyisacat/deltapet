cmake_minimum_required(VERSION 3.20)
project(deltapet-linux LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Multimedia Network DBus)
find_package(LayerShellQt QUIET)

add_executable(deltapet main.cpp Shortcut.h)
target_link_libraries(deltapet PRIVATE Qt6::Widgets Qt6::Multimedia Qt6::Network Qt6::DBus)
if(LayerShellQt_FOUND)
  target_link_libraries(deltapet PRIVATE LayerShellQt::Interface)
  target_compile_definitions(deltapet PRIVATE HAVE_LAYERSHELL)
endif()

install(TARGETS deltapet RUNTIME DESTINATION bin)
