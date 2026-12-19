add_library(treesitterjson STATIC
    src/parser.c
)

target_include_directories(treesitterjson SYSTEM PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_link_libraries(treesitterjson PUBLIC treesitterruntime)

set_target_properties(treesitterjson PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
)
