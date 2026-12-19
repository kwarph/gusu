add_library(treesitterSql STATIC
    src/parser.c
    src/scanner.c
)

target_include_directories(treesitterSql SYSTEM PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_link_libraries(treesitterSql PUBLIC treesitterruntime)

set_target_properties(treesitterSql PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
)
