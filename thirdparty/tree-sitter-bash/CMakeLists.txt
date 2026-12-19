add_library(treesitterbash STATIC
    src/parser.c
    src/scanner.c
)

target_include_directories(treesitterbash SYSTEM PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_link_libraries(treesitterbash PUBLIC treesitterruntime)

set_target_properties(treesitterbash PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
)
