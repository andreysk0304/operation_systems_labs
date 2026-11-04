cmake_minimum_required(VERSION 3.16)
project(osi_lab4 C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

add_library(lab4_shared STATIC shared.c)
add_executable(lab4 main.c)
add_executable(lab4_child1 child1.c)
set_target_properties(lab4_child1 PROPERTIES OUTPUT_NAME child1)
add_executable(lab4_child2 child2.c)
set_target_properties(lab4_child2 PROPERTIES OUTPUT_NAME child2)

target_link_libraries(lab4 PRIVATE lab4_shared)
target_link_libraries(lab4_child1 PRIVATE lab4_shared)
target_link_libraries(lab4_child2 PRIVATE lab4_shared)
target_compile_definitions(lab4 PRIVATE
    CHILD1_PATH="$<TARGET_FILE:lab4_child1>"
    CHILD2_PATH="$<TARGET_FILE:lab4_child2>"
)
add_dependencies(lab4 lab4_child1 lab4_child2)
