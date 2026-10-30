cmake_minimum_required(VERSION 3.21)
project(tasks LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Test)

add_library(taskscore STATIC
    taskmodel.cpp taskmodel.h
    taskfilterproxy.cpp taskfilterproxy.h
    workdays.cpp workdays.h
    csvimport.cpp csvimport.h
)
target_link_libraries(taskscore PUBLIC Qt6::Core Qt6::Gui)
target_include_directories(taskscore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(tasks main.cpp mainwindow.cpp mainwindow.h newtaskdialog.cpp newtaskdialog.h)
target_link_libraries(tasks PRIVATE taskscore Qt6::Widgets)

enable_testing()
add_subdirectory(tests)
