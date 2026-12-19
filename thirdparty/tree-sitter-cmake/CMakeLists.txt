add_library(treesittercmake STATIC
    src/parser.c
    src/scanner.c
)

target_include_directories(treesittercmake SYSTEM PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_link_libraries(treesittercmake PUBLIC treesitterruntime)

set_target_properties(treesittercmake PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
)
