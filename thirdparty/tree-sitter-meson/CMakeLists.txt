add_library(treesittermeson STATIC
    src/parser.c
)

target_include_directories(treesittermeson SYSTEM PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_link_libraries(treesittermeson PUBLIC treesitterruntime)

set_target_properties(treesittermeson PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
)
