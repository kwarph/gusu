add_library(treesittertoml STATIC
    src/parser.c
    src/scanner.c
)

target_include_directories(treesittertoml SYSTEM PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_link_libraries(treesittertoml PUBLIC treesitterruntime)

set_target_properties(treesittertoml PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
)
