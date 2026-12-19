add_library(treesitterhtml STATIC
    src/parser.c
    src/scanner.c
)

target_include_directories(treesitterhtml SYSTEM PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_link_libraries(treesitterhtml PUBLIC treesitterruntime)

set_target_properties(treesitterhtml PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
)
