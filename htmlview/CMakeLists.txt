# Standalone shared HTML view library: litehtml layout with a QPainter backend. It does not
# depend on gusucore, so other applications and plugins can use it without the IDE core.
set(TARGET gusuhtmlview)

add_library(${TARGET} SHARED
    SuHtmlView.h SuHtmlView.cpp
    SuHtmlViewGlobal.h
    private/SuHtmlContainer.h private/SuHtmlContainer.cpp
)

set_target_properties(${TARGET} PROPERTIES
    VERSION ${PROJECT_VERSION}
    SOVERSION ${PROJECT_VERSION_MAJOR}
    POSITION_INDEPENDENT_CODE ON
    BUILD_RPATH "$ORIGIN"
)
if(APPLE)
    set_target_properties(${TARGET} PROPERTIES INSTALL_RPATH "@loader_path")
endif()

target_include_directories(${TARGET} PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}"
)
target_include_directories(${TARGET} PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/private"
)

target_link_libraries(${TARGET}
    PUBLIC Qt6::Widgets
    PRIVATE litehtml
)
target_compile_definitions(${TARGET} PRIVATE GUSUHTMLVIEW_LIBRARY)

install(TARGETS ${TARGET}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${GUSU_LIBRARY_RUNTIME_INSTALL_DIR}
)
