add_library(treesitterxml STATIC
    src/parser.c
    src/scanner.c
)

target_include_directories(treesitterxml SYSTEM PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/common"
)

target_link_libraries(treesitterxml PUBLIC treesitterruntime)

set_target_properties(treesitterxml PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
)
