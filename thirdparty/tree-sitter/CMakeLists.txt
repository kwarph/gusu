add_library(treesitterruntime STATIC
    lib/src/lib.c
)

target_include_directories(treesitterruntime SYSTEM PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/lib/include"
)

set_target_properties(treesitterruntime PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
)
