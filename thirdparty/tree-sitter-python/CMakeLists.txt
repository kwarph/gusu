add_library(treesitterpython STATIC
    src/parser.c
    src/scanner.c
)

target_include_directories(treesitterpython SYSTEM PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_link_libraries(treesitterpython PUBLIC treesitterruntime)

set_target_properties(treesitterpython PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
)
