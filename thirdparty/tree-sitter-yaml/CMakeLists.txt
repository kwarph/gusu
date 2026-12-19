add_library(treesitteryaml STATIC
    src/parser.c
    src/scanner.c
)

target_include_directories(treesitteryaml SYSTEM PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_compile_definitions(treesitteryaml PRIVATE YAML_SCHEMA=core)
target_link_libraries(treesitteryaml PUBLIC treesitterruntime)

set_target_properties(treesitteryaml PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
)
