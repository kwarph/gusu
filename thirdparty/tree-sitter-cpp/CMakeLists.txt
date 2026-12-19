add_library(treesittercpp STATIC
    src/parser.c
    src/scanner.c
)

target_include_directories(treesittercpp SYSTEM PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_link_libraries(treesittercpp PUBLIC treesitterruntime)

set_target_properties(treesittercpp PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
)
