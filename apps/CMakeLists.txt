# Every application keeps its own gusu.svg for runtime window icons and gusu.ico for the Windows
# executable resource. The SVG is compiled into the executable's Qt resources; the ICO is
# compiled as a Windows resource script on WIN32 only, referencing the file by absolute path.
function(gusu_add_app_icon target resourcePrefix)
    qt_add_resources(${target} "${target}_appicon"
        PREFIX "/${resourcePrefix}/icons"
        BASE "${CMAKE_CURRENT_SOURCE_DIR}"
        FILES gusu.svg
    )
    if(WIN32)
        set(GUSU_APP_ICON_PATH "${CMAKE_CURRENT_SOURCE_DIR}/gusu.ico")
        if(NOT EXISTS "${GUSU_APP_ICON_PATH}")
            message(FATAL_ERROR "gusu: missing Windows application icon ${GUSU_APP_ICON_PATH} for ${target}")
        endif()
        configure_file("${CMAKE_SOURCE_DIR}/cmake/AppIcon.rc.in"
                       "${CMAKE_CURRENT_BINARY_DIR}/${target}_appicon.rc" @ONLY)
        target_sources(${target} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/${target}_appicon.rc")
    endif()
endfunction()

add_subdirectory(gusu_cpp)
add_subdirectory(gusu_rust)
add_subdirectory(gusu_python)
