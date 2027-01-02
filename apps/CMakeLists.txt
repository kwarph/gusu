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
    if(APPLE)
        set(GUSU_APP_ICNS "${CMAKE_CURRENT_SOURCE_DIR}/gusu.icns")
        if(NOT EXISTS "${GUSU_APP_ICNS}")
            message(FATAL_ERROR "gusu: missing macOS application icon ${GUSU_APP_ICNS} for ${target}")
        endif()
        target_sources(${target} PRIVATE "${GUSU_APP_ICNS}")
        set_source_files_properties("${GUSU_APP_ICNS}" PROPERTIES MACOSX_PACKAGE_LOCATION "Resources")
        set_target_properties(${target} PROPERTIES
            MACOSX_BUNDLE TRUE
            MACOSX_BUNDLE_BUNDLE_NAME "${target}"
            MACOSX_BUNDLE_GUI_IDENTIFIER "org.gusu.${target}"
            MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
            MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
            MACOSX_BUNDLE_ICON_FILE "gusu.icns"
            INSTALL_RPATH "@executable_path/../Frameworks"
        )
    endif()
endfunction()

add_subdirectory(gusu_cpp)
add_subdirectory(gusu_rust)
add_subdirectory(gusu_python)
