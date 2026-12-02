cmake_minimum_required(VERSION 3.16)
project(osi_lab5 C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

add_library(lab5_impl1 SHARED implementation1.c)
add_library(lab5_impl2 SHARED implementation2.c)
target_link_libraries(lab5_impl1 PRIVATE m)
target_link_libraries(lab5_impl2 PRIVATE m)

add_executable(lab5_linked main.c)
target_link_libraries(lab5_linked PRIVATE lab5_impl1)

add_executable(lab5_dynamic main.c)
target_compile_definitions(lab5_dynamic PRIVATE
    LOAD_AT_RUNTIME
    LIBRARY1="$<TARGET_FILE_NAME:lab5_impl1>"
    LIBRARY2="$<TARGET_FILE_NAME:lab5_impl2>"
)
target_link_libraries(lab5_dynamic PRIVATE ${CMAKE_DL_LIBS})
add_dependencies(lab5_dynamic lab5_impl1 lab5_impl2)
