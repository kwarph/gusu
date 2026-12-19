add_library(treesittermake STATIC
    src/parser.c
)

target_include_directories(treesittermake SYSTEM PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_link_libraries(treesittermake PUBLIC treesitterruntime)

set_target_properties(treesittermake PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
)
