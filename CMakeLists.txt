cmake_minimum_required(VERSION 3.23)

project(gusu
    VERSION 0.2.0
    LANGUAGES C CXX
)

include(GNUInstallDirs)

# The application prefix has a fixed shared-library directory. GNUInstallDirs may otherwise
# select lib64 on hosts that use it, while plugin RPATHs and the packaging scripts assume lib.
if(NOT CMAKE_INSTALL_LIBDIR STREQUAL "lib")
    message(STATUS "gusu: using lib instead of CMAKE_INSTALL_LIBDIR=${CMAKE_INSTALL_LIBDIR} for the application prefix")
    set(CMAKE_INSTALL_LIBDIR "lib" CACHE PATH "Object code libraries (gusu prefix layout)" FORCE)
endif()

# Windows loads a DLL from the directory of the executable before PATH, and qt.conf does not
# affect that lookup. Keep the DLLs next to the applications on Windows; on other platforms
# all shared libraries stay in lib/.
if(WIN32)
    # The application targets compile their per-product .ico through a resource script; the
    # executable icon is an RT_GROUP_ICON resource Windows Explorer and the taskbar read.
    enable_language(RC)
    set(GUSU_LIBRARY_RUNTIME_INSTALL_DIR "${CMAKE_INSTALL_BINDIR}")
else()
    set(GUSU_LIBRARY_RUNTIME_INSTALL_DIR "${CMAKE_INSTALL_LIBDIR}")
endif()

if(UNIX AND NOT APPLE)
    # Executables live in bin/, libraries in lib/, and gusu plugins in lib/gusu/plugins/<bucket>.
    # The entries that do not match a target's location are harmless; one install RPATH covers
    # applications, shared libraries and plugins.
    set(CMAKE_INSTALL_RPATH "$ORIGIN;$ORIGIN/../${CMAKE_INSTALL_LIBDIR};$ORIGIN/../../..")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# The real-clangd outline test points clangd at the build's compile database. Generate it
# by default so Release and CI builds exercise the same path as a local Debug build.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    message(STATUS "Setting build type to 'Debug' as none was specified.")
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Choose the type of build." FORCE)
    set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS "Debug" "Release" "MinSizeRel" "RelWithDebInfo")
endif()

# gusu adds QCW with EXCLUDE_FROM_ALL: its libraries are used, but its test executables are
# not built. If QCW still registers them with CTest, the suite contains tests whose
# executables do not exist. Keep the embedded QCW tests disabled; gusu has its own suite.
set(QCW_BUILD_TESTS OFF CACHE BOOL "Build the QCW test suite" FORCE)
set(QCWDOCK_BUILD_TESTS OFF CACHE BOOL "Build the QCW docking test suite" FORCE)

# QCW and qcwdocking currently add GCC-style -Werror=... flags unconditionally. Do not let
# those options break an MSVC build; the warning policy can be restored once QCW guards its
# flags for MSVC.
if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
    set(QCW_TREAT_WARNINGS_AS_ERRORS OFF CACHE BOOL "Treat QCW warnings as errors" FORCE)
    set(QCWDOCK_TREAT_WARNINGS_AS_ERRORS OFF CACHE BOOL "Treat qcwdocking warnings as errors" FORCE)
endif()

if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
    add_compile_options(
        $<$<COMPILE_LANGUAGE:CXX>:/we4700>
        $<$<COMPILE_LANGUAGE:CXX>:/we4715>
        $<$<COMPILE_LANGUAGE:CXX>:/utf-8>
    )
else()
    add_compile_options(
        $<$<COMPILE_LANGUAGE:CXX>:-Werror=uninitialized>
        $<$<COMPILE_LANGUAGE:CXX>:-Werror=return-type>
    )
endif()

if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    add_compile_definitions(GUSU_DEBUG)
endif()

option(GUSU_BUILD_TESTS "Build the test suite" ON)

set(QCW_PREFIX "$ENV{HOME}/Libs" CACHE PATH "QCW installation prefix (GUSU_USE_SYSTEM_QCW=ON only)")
option(GUSU_USE_SYSTEM_QCW "Use an installed qcw instead of the bundled submodule" OFF)

find_package(Qt6 6.10 REQUIRED COMPONENTS Widgets Concurrent Svg Core5Compat)

if(GUSU_USE_SYSTEM_QCW)
    # QCW 2.0 moved the docking widgets into the standalone qcw-docking project, which installs
    # its own `qcwdocking` package next to QCW. qcwConfig.cmake looks it up through the same
    # prefix, and its catalogs land in qcw_DATA_DIR/translations with QCW's own.
    list(PREPEND CMAKE_PREFIX_PATH "${QCW_PREFIX}")
    find_package(qcwdocking 2.0 CONFIG REQUIRED)
    find_package(qcw 2.0 CONFIG REQUIRED)

    set(GUSU_QCW_THEMES_DIR "${qcw_DATA_DIR}/themes")
    set(GUSU_QCW_TRANSLATIONS_DIR "${qcw_DATA_DIR}/translations")
else()
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/qcw/CMakeLists.txt")
        message(FATAL_ERROR
            "thirdparty/qcw is missing. Run 'git submodule update --init --recursive', "
            "or configure with -DGUSU_USE_SYSTEM_QCW=ON to use an installed qcw.")
    endif()

    # The bundled copy is a build dependency only; its install rules must not leak into
    # gusu's install target (qcw's examples are not built here).
    set(_gusu_skip_install_rules "${CMAKE_SKIP_INSTALL_RULES}")
    set(CMAKE_SKIP_INSTALL_RULES TRUE)
    add_subdirectory(thirdparty/qcw EXCLUDE_FROM_ALL)
    set(CMAKE_SKIP_INSTALL_RULES "${_gusu_skip_install_rules}")

    # The subproject defines its raw target names; expose the same namespaced targets the
    # installed package exports, so every target below links one name in both modes.
    if(NOT TARGET QCW::qcw)
        add_library(QCW::qcw ALIAS qcommonworkbench)
    endif()
    if(NOT TARGET QCWDOCK::qcwdocking)
        add_library(QCWDOCK::qcwdocking ALIAS qcwdocking)
    endif()

    set(GUSU_QCW_THEMES_DIR "${CMAKE_CURRENT_SOURCE_DIR}/themes")
    set(GUSU_QCW_TRANSLATIONS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/qcw/translations")
    set(GUSU_QCWDOCKING_TRANSLATIONS_DIR
        "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/qcw/third_party/qcw-docking/translations")
endif()

set(GUSU_TRANSLATIONS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/translations")

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")

# The workbench resolves themes and translations from the resource prefix.
# An installed qcw_DATA_DIR already holds QCW's catalogs; the bundled build keeps them in the
# submodule. gusu's editor syntax themes live under the same `themes/` root, but must also be
# deployed when QCW is installed (its data directory does not contain them).
add_custom_target(gusu_deploy_qcw_data ALL
    COMMAND ${CMAKE_COMMAND} -E copy_directory
    "${GUSU_QCW_THEMES_DIR}" "${CMAKE_BINARY_DIR}/share/gusu/themes"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
    "${CMAKE_CURRENT_SOURCE_DIR}/themes/editor" "${CMAKE_BINARY_DIR}/share/gusu/themes/editor"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
    "${GUSU_QCW_TRANSLATIONS_DIR}" "${CMAKE_BINARY_DIR}/share/gusu/translations"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
    "${GUSU_TRANSLATIONS_DIR}" "${CMAKE_BINARY_DIR}/share/gusu/translations"
    COMMENT "Deploying QCW, gusu and editor themes and translations to share/gusu"
)

if(DEFINED GUSU_QCWDOCKING_TRANSLATIONS_DIR AND EXISTS "${GUSU_QCWDOCKING_TRANSLATIONS_DIR}")
    add_custom_command(TARGET gusu_deploy_qcw_data POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${GUSU_QCWDOCKING_TRANSLATIONS_DIR}" "${CMAKE_BINARY_DIR}/share/gusu/translations"
        COMMENT "Deploying qcw-docking translations to share/gusu"
    )
endif()

# The cross-plugin contract shelf: header-only interfaces, types and keys a plugin publishes
# for the other plugins in this repository. It is not an SDK: nothing here is installed, and
# a plugin is reached through a documented contract (service protocol, SPI resolution or view
# type), never by linking it.
add_library(gusuplugincontracts INTERFACE)
target_include_directories(gusuplugincontracts INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}/plugins/contracts")

# Every gusu plugin is a standalone library in one explicit bucket directory. The loader is not
# recursive; the application passes the bucket names it loads to QcwWorkbench. The destination
# is the directory below the prefix, used both for the build tree and for installation.
function(gusu_deploy_plugin target destination)
    set_target_properties(${target} PROPERTIES
        LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/${destination}"
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/${destination}"
    )
    if(APPLE)
        # The packaged bundle keeps plugin modules below Contents/lib/gusu/plugins/<bucket> and
        # the gusu/QCW libraries and Qt frameworks in Contents/Frameworks.
        set_target_properties(${target} PROPERTIES
            INSTALL_RPATH "@loader_path/../../../../Frameworks"
        )
    endif()
    install(TARGETS ${target}
        LIBRARY DESTINATION "${destination}"
        RUNTIME DESTINATION "${destination}"
    )
endfunction()

function(gusu_add_view_plugin target)
    qt_add_plugin(${target} ${ARGN})

    set_target_properties(${target} PROPERTIES
        POSITION_INDEPENDENT_CODE ON
    )

    target_link_libraries(${target} PRIVATE
        QCW::qcw
        QCWDOCK::qcwdocking
        gusucore
        gusuplugincontracts
        Qt6::Widgets
    )

    gusu_deploy_plugin(${target} "lib/gusu/plugins/gusucommon")
endfunction()

add_subdirectory(thirdparty)
if(NOT GUSU_USE_SYSTEM_QCW)
    if(WIN32)
        # QCW is added before gusu's output-directory variables are set. Put its runtime
        # libraries next to gusucore and the applications, as the Windows loader requires.
        set_target_properties(qcommonworkbench qcwdocking PROPERTIES
            RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
    endif()
    # The bundled QCW libraries have no build-tree dependencies of their own; give them a
    # non-empty build RPATH so the install step can rewrite it for the packaged layout.
    set_target_properties(qcommonworkbench qcwdocking PROPERTIES BUILD_RPATH "$ORIGIN")
    if(APPLE)
        set_target_properties(qcommonworkbench qcwdocking PROPERTIES INSTALL_RPATH "@loader_path")
    endif()
endif()
add_subdirectory(core)
add_subdirectory(htmlview)
add_subdirectory(plugins)

if(NOT GUSU_USE_SYSTEM_QCW)
    install(TARGETS qcommonworkbench qcwdocking
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
        RUNTIME DESTINATION ${GUSU_LIBRARY_RUNTIME_INSTALL_DIR}
    )
endif()

install(DIRECTORY "${CMAKE_BINARY_DIR}/share/gusu/themes/" DESTINATION "share/gusu/themes")
install(DIRECTORY "${CMAKE_BINARY_DIR}/share/gusu/translations/" DESTINATION "share/gusu/translations")

install(FILES LICENSE README.md CHANGELOG.md CONTRIBUTING.md SECURITY.md THIRD_PARTY_NOTICES.md
    DESTINATION "${CMAKE_INSTALL_DOCDIR}")
install(DIRECTORY docs/manual DESTINATION "${CMAKE_INSTALL_DOCDIR}")
# Install the third-party license files without copying the vendored source tree (or any
# nested build directories) into share/doc. Preserve each file's directory below thirdparty/.
file(GLOB_RECURSE GUSU_THIRDPARTY_FILES
    LIST_DIRECTORIES false
    CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/*"
)
foreach(thirdparty_file IN LISTS GUSU_THIRDPARTY_FILES)
    get_filename_component(thirdparty_name "${thirdparty_file}" NAME)
    file(RELATIVE_PATH thirdparty_relative "${CMAKE_CURRENT_SOURCE_DIR}" "${thirdparty_file}")
    if(thirdparty_name MATCHES "^LICENSE"
            AND NOT thirdparty_relative MATCHES "(^|/)build(/|$)"
            AND NOT thirdparty_relative MATCHES "(^|/)\\.git(/|$)")
        get_filename_component(thirdparty_dir "${thirdparty_relative}" DIRECTORY)
        install(FILES "${thirdparty_file}" DESTINATION "${CMAKE_INSTALL_DOCDIR}/${thirdparty_dir}")
    endif()
endforeach()
install(FILES
    core/resources/icons/codicons/LICENSE
    core/resources/icons/codicons/LICENSE-CODE
    DESTINATION "${CMAKE_INSTALL_DOCDIR}/licenses"
)

# Removing or renaming a plugin target leaves its previously deployed .so behind, and the
# plugin loader would still load it against a newer core. Drop the known retired ones at
# configure time from every deployed plugin directory; add a name here when a plugin target
# is removed or renamed.
set(GUSU_RETIRED_PLUGINS
    libgsconsole.so
    libgsproblems.so
    libgsdebug.so
    libgscargoeditor.so
)
set(GUSU_RETIRED_PLUGIN_DIRS
    "${CMAKE_BINARY_DIR}/lib/gusu/plugins/gusucommon"
    "${CMAKE_BINARY_DIR}/lib/gusu/plugins/gusucpp"
    "${CMAKE_BINARY_DIR}/lib/gusu/plugins/gusurust"
    "${CMAKE_BINARY_DIR}/lib/gusu/plugins/gusupython"
)
foreach(retired IN LISTS GUSU_RETIRED_PLUGINS)
    foreach(plugin_dir IN LISTS GUSU_RETIRED_PLUGIN_DIRS)
        if(EXISTS "${plugin_dir}/${retired}")
            file(REMOVE "${plugin_dir}/${retired}")
            message(STATUS "gusu: removed retired plugin ${plugin_dir}/${retired}")
        endif()
    endforeach()
endforeach()

# The earlier layout kept plugins and resources under bin/. Remove those copies from existing
# build trees: the app-local resource sources would otherwise find them before the new prefix
# layout and hide missing migrations.
foreach(stale_directory IN ITEMS
    "${CMAKE_BINARY_DIR}/bin/plugins"
    "${CMAKE_BINARY_DIR}/bin/rust"
    "${CMAKE_BINARY_DIR}/bin/themes"
    "${CMAKE_BINARY_DIR}/bin/translations")
    if(EXISTS "${stale_directory}")
        file(REMOVE_RECURSE "${stale_directory}")
        message(STATUS "gusu: removed retired deployment directory ${stale_directory}")
    endif()
endforeach()

add_subdirectory(apps)

if(GUSU_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

# The gusu CMake package is only installable when QCW comes from an installed package: in
# bundled-submodule mode the QCW targets are local build targets that are not exported, and
# CMake refuses to export a target that links to them.
if(GUSU_USE_SYSTEM_QCW)
    include(CMakePackageConfigHelpers)
    set(GUSU_CMAKE_DIR "${CMAKE_INSTALL_LIBDIR}/cmake/gusu")

    install(EXPORT gusuTargets
        NAMESPACE gusu::
        DESTINATION "${GUSU_CMAKE_DIR}"
        FILE gusuTargets.cmake)

    configure_package_config_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/gusuConfig.cmake.in"
        "${CMAKE_CURRENT_BINARY_DIR}/gusuConfig.cmake"
        INSTALL_DESTINATION "${GUSU_CMAKE_DIR}")

    write_basic_package_version_file(
        "${CMAKE_CURRENT_BINARY_DIR}/gusuConfigVersion.cmake"
        VERSION "${PROJECT_VERSION}"
        COMPATIBILITY SameMajorVersion)

    install(FILES
        "${CMAKE_CURRENT_BINARY_DIR}/gusuConfig.cmake"
        "${CMAKE_CURRENT_BINARY_DIR}/gusuConfigVersion.cmake"
        DESTINATION "${GUSU_CMAKE_DIR}")
else()
    message(STATUS "gusu: CMake package install disabled (bundled QCW is not exported)")
endif()
