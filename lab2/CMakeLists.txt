add_library(lab2_io io.c)

add_executable(parent parent.c)
add_executable(child1 child1.c)
add_executable(child2 child2.c)

target_link_libraries(parent PRIVATE lab2_io)
target_link_libraries(child2 PRIVATE lab2_io)

target_compile_definitions(parent PRIVATE
    CHILD1_PATH="$<TARGET_FILE:child1>"
    CHILD2_PATH="$<TARGET_FILE:child2>"
)
add_dependencies(parent child1 child2)
