cmake_minimum_required(VERSION 3.16)
project(osi_lab3 C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

find_package(Threads REQUIRED)
add_executable(lab3 main.c)
target_link_libraries(lab3 PRIVATE Threads::Threads)
