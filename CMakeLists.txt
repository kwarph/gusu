cmake_minimum_required(VERSION 3.23)

project(gusu
    VERSION 0.1.0
    LANGUAGES C CXX
)

include(GNUInstallDirs)

if(UNIX AND NOT APPLE)
    # Installed binaries live under bin/, bin/plugins/, bin/rust/ and bin/rust/plugins/.
    # The extra relative entries are harmless for locations that do not match and let one
    # install RPATH cover applications, plugins and libraries in the staged package.
    set(CMAKE_INSTALL_RPATH
        "$ORIGIN;$ORIGIN/../${CMAKE_INSTALL_LIBDIR};$ORIGIN/../../${CMAKE_INSTALL_LIBDIR};$ORIGIN/../../../${CMAKE_INSTALL_LIBDIR}")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    message(STATUS "Setting build type to 'Debug' as none was specified.")
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Choose the type of build." FORCE)
    set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS "Debug" "Release" "MinSizeRel" "RelWithDebInfo")
endif()

add_compile_options(
    $<$<COMPILE_LANGUAGE:CXX>:-Werror=uninitialized>
    $<$<COMPILE_LANGUAGE:CXX>:-Werror=return-type>
)

if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    add_compile_definitions(GUSU_DEBUG)
endif()

option(GUSU_BUILD_TESTS "Build the test suite" ON)

set(QCW_PREFIX "$ENV{HOME}/Libs" CACHE PATH "QCW installation prefix (GUSU_USE_SYSTEM_QCW=ON only)")
option(GUSU_USE_SYSTEM_QCW "Use an installed qcw instead of the bundled submodule" OFF)

find_package(Qt6 6.10 REQUIRED COMPONENTS Widgets Concurrent Svg)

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

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")

# QCW resolves its themes and translations next to the executable at run time. An installed
# qcw_DATA_DIR already holds both catalogs; the bundled build keeps them in the submodule.
# gusu's editor syntax themes live under the same `themes/` root, but must also be deployed
# when QCW is installed (its data directory does not contain them).
add_custom_target(gusu_deploy_qcw_data ALL
    COMMAND ${CMAKE_COMMAND} -E copy_directory
    "${GUSU_QCW_THEMES_DIR}" "${CMAKE_BINARY_DIR}/bin/themes"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
    "${CMAKE_CURRENT_SOURCE_DIR}/themes/editor" "${CMAKE_BINARY_DIR}/bin/themes/editor"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
    "${GUSU_QCW_TRANSLATIONS_DIR}" "${CMAKE_BINARY_DIR}/bin/translations"
    COMMENT "Deploying QCW and editor themes and translations to bin"
)

if(DEFINED GUSU_QCWDOCKING_TRANSLATIONS_DIR AND EXISTS "${GUSU_QCWDOCKING_TRANSLATIONS_DIR}")
    add_custom_command(TARGET gusu_deploy_qcw_data POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${GUSU_QCWDOCKING_TRANSLATIONS_DIR}" "${CMAKE_BINARY_DIR}/bin/translations"
        COMMENT "Deploying qcw-docking translations to bin"
    )
endif()

# The cross-plugin contract shelf: header-only interfaces, types and keys a plugin publishes
# for the other plugins in this repository. It is not an SDK: nothing here is installed, and
# a plugin is reached through a documented contract (service protocol, SPI resolution or view
# type), never by linking it.
add_library(gusuplugincontracts INTERFACE)
target_include_directories(gusuplugincontracts INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}/plugins/contracts")

# Plugin taxonomy used by the packaging step: language/editor plugins are profile-neutral,
# IDE plugins belong to one product profile. The loader is still driven by the deployed
# directory, but these properties let later packaging split the sets without reclassifying
# targets by their names.
# A product that owns a private plugin directory gets the plugins it can load, not every
# plugin in the build tree. The canonical bin/plugins copy stays for tests and for the
# gusu_cpp product; each helper below also copies into bin/rust/plugins when the target
# belongs to the Rust product's plugin set.
function(gusu_deploy_plugin_to_app target app)
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/bin/${app}/plugins"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "$<TARGET_FILE:${target}>" "${CMAKE_BINARY_DIR}/bin/${app}/plugins/"
        COMMENT "Deploying ${target} to bin/${app}/plugins"
    )
endfunction()

function(gusu_mark_language_plugin target language)
    set_target_properties(${target} PROPERTIES
        GUSU_PLUGIN_KIND "language"
        GUSU_LANGUAGE "${language}"
    )
    set_property(GLOBAL APPEND PROPERTY GUSU_PLUGIN_TARGETS ${target})
    # Language/editor support is profile-neutral: both products load it.
    gusu_deploy_plugin_to_app(${target} rust)
endfunction()

function(gusu_mark_ide_plugin target profile)
    set_target_properties(${target} PROPERTIES
        GUSU_PLUGIN_KIND "ide"
        GUSU_IDE_PROFILE "${profile}"
    )
    set_property(GLOBAL APPEND PROPERTY GUSU_PLUGIN_TARGETS ${target})
    if(profile STREQUAL "rust")
        gusu_deploy_plugin_to_app(${target} rust)
    endif()
endfunction()

function(gusu_mark_shared_plugin target)
    set_target_properties(${target} PROPERTIES
        GUSU_PLUGIN_KIND "shared"
    )
    set_property(GLOBAL APPEND PROPERTY GUSU_PLUGIN_TARGETS ${target})
    gusu_deploy_plugin_to_app(${target} rust)
endfunction()

# Every gusu view plugin is a standalone library: the loader is not recursive, so the
# library has to sit directly in <appdir>/plugins, where QcwWorkbench looks.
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

    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/bin/plugins"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "$<TARGET_FILE:${target}>" "${CMAKE_BINARY_DIR}/bin/plugins/"
        COMMENT "Deploying ${target} to bin/plugins"
    )

    # A view plugin that is not otherwise marked is shared infrastructure (Problems,
    # Search, diff, debug views, ...): both products load it.
    gusu_mark_shared_plugin(${target})
endfunction()

add_subdirectory(thirdparty)
if(NOT GUSU_USE_SYSTEM_QCW)
    # The bundled QCW libraries have no build-tree dependencies of their own; give them a
    # non-empty build RPATH so the install step can rewrite it for the packaged layout.
    set_target_properties(qcommonworkbench qcwdocking PROPERTIES BUILD_RPATH "$ORIGIN")
endif()
add_subdirectory(core)
add_subdirectory(htmlview)
add_subdirectory(plugins)

if(NOT GUSU_USE_SYSTEM_QCW)
    install(TARGETS qcommonworkbench qcwdocking
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    )
endif()

get_property(gusu_plugin_targets GLOBAL PROPERTY GUSU_PLUGIN_TARGETS)
list(REMOVE_DUPLICATES gusu_plugin_targets)
foreach(plugin_target IN LISTS gusu_plugin_targets)
    install(TARGETS ${plugin_target}
        LIBRARY DESTINATION ${CMAKE_INSTALL_BINDIR}/plugins
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}/plugins
    )
    get_target_property(plugin_kind ${plugin_target} GUSU_PLUGIN_KIND)
    get_target_property(plugin_profile ${plugin_target} GUSU_IDE_PROFILE)
    if(plugin_kind STREQUAL "language" OR plugin_kind STREQUAL "shared" OR plugin_profile STREQUAL "rust")
        install(TARGETS ${plugin_target}
            LIBRARY DESTINATION ${CMAKE_INSTALL_BINDIR}/rust/plugins
            RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}/rust/plugins
        )
    endif()
endforeach()

install(DIRECTORY "${CMAKE_BINARY_DIR}/bin/themes/" DESTINATION "${CMAKE_INSTALL_BINDIR}/themes")
install(DIRECTORY "${CMAKE_BINARY_DIR}/bin/translations/" DESTINATION "${CMAKE_INSTALL_BINDIR}/translations")
install(DIRECTORY "${CMAKE_BINARY_DIR}/bin/rust/themes/" DESTINATION "${CMAKE_INSTALL_BINDIR}/rust/themes")
install(DIRECTORY "${CMAKE_BINARY_DIR}/bin/rust/translations/"
    DESTINATION "${CMAKE_INSTALL_BINDIR}/rust/translations")

install(FILES LICENSE README.md CHANGELOG.md CONTRIBUTING.md SECURITY.md THIRD_PARTY_NOTICES.md
    DESTINATION "${CMAKE_INSTALL_DOCDIR}")
install(DIRECTORY docs/manual DESTINATION "${CMAKE_INSTALL_DOCDIR}")
install(DIRECTORY thirdparty
    DESTINATION "${CMAKE_INSTALL_DOCDIR}"
    FILES_MATCHING PATTERN "LICENSE*"
)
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
    "${CMAKE_BINARY_DIR}/bin/plugins"
    "${CMAKE_BINARY_DIR}/bin/rust/plugins"
)
foreach(retired IN LISTS GUSU_RETIRED_PLUGINS)
    foreach(plugin_dir IN LISTS GUSU_RETIRED_PLUGIN_DIRS)
        if(EXISTS "${plugin_dir}/${retired}")
            file(REMOVE "${plugin_dir}/${retired}")
            message(STATUS "gusu: removed retired plugin ${plugin_dir}/${retired}")
        endif()
    endforeach()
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

if(UNIX)
    set(CPACK_PACKAGE_NAME "gusu")
    set(CPACK_PACKAGE_VENDOR "gusu contributors")
    set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Native C/C++ and Rust IDE")
    set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
    set(CPACK_PACKAGE_FILE_NAME "gusu-${PROJECT_VERSION}-${CMAKE_SYSTEM_NAME}-${CMAKE_SYSTEM_PROCESSOR}")
    set(CPACK_GENERATOR "TGZ")
    set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_SOURCE_DIR}/LICENSE")
    include(CPack)
endif()
