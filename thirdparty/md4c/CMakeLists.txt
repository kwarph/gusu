add_library(md4c STATIC
    src/md4c.c
    src/md4c-html.c
    src/entity.c
)

target_include_directories(md4c SYSTEM PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

set_target_properties(md4c PROPERTIES
    C_STANDARD 99
    C_STANDARD_REQUIRED ON
    POSITION_INDEPENDENT_CODE ON
)

# Qt6Gui links the system libmd4c, so md4c symbols in a plugin would otherwise bind to the
# system library at load time. Our local md4c has an extended MD_BLOCK_H_DETAIL; keep the
# statically linked copy private to each consumer so the ABI always matches its headers.
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(md4c PRIVATE -fvisibility=hidden)
endif()
