# Tests are plain executables that return 0 on success and print ok/FAIL lines; no Qt Test
# dependency. Every GUI-dependent test runs offscreen and gets its own configuration root, so
# tests can run in parallel without sharing settings or workspaces.

add_executable(gusu_test_tool TestTool.cpp)
target_link_libraries(gusu_test_tool PRIVATE Qt6::Core)

add_library(gusu_test_bootstrap OBJECT TestBootstrap.cpp)
target_link_libraries(gusu_test_bootstrap PRIVATE Qt6::Core)
link_libraries(gusu_test_bootstrap)

# CTest runs test executables from the build tree. On Windows the Qt runtime is an external
# installation and QCW may come from a package, so prepend their DLL directories to PATH;
# otherwise the loader fails before main with 0xC0000135. The Windows offscreen platform uses
# Qt's FreeType font database, which needs a font directory because Qt 6.12 ships no fonts.
set(GUSU_TEST_ENVIRONMENT_MODIFICATIONS "")
if(WIN32)
    set(GUSU_TEST_ENVIRONMENT_MODIFICATIONS
        "PATH=path_list_prepend:$<TARGET_FILE_DIR:QCWDOCK::qcwdocking>"
        "PATH=path_list_prepend:$<TARGET_FILE_DIR:QCW::qcw>"
        "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
    if(DEFINED ENV{WINDIR})
        file(TO_CMAKE_PATH "$ENV{WINDIR}/Fonts" gusu_test_font_dir)
    else()
        set(gusu_test_font_dir "C:/Windows/Fonts")
    endif()
    if(EXISTS "${gusu_test_font_dir}")
        list(APPEND GUSU_TEST_ENVIRONMENT_MODIFICATIONS
            "QT_QPA_FONTDIR=set:${gusu_test_font_dir}")
    endif()
endif()

# Multi-config generators add a configuration directory below each plugin bucket; the test
# plugin finder must look there instead of directly in the bucket.
if(CMAKE_CONFIGURATION_TYPES)
    add_compile_definitions(GUSU_TEST_PLUGIN_CONFIG_DIR="$<CONFIG>")
else()
    add_compile_definitions(GUSU_TEST_PLUGIN_CONFIG_DIR="")
endif()

set(GUSU_COMMON_PLUGIN_DIR "${CMAKE_BINARY_DIR}/lib/gusu/plugins/gusucommon")
set(GUSU_CPP_PLUGIN_DIR "${CMAKE_BINARY_DIR}/lib/gusu/plugins/gusucpp")
set(GUSU_RUST_PLUGIN_DIR "${CMAKE_BINARY_DIR}/lib/gusu/plugins/gusurust")
set(GUSU_PYTHON_PLUGIN_DIR "${CMAKE_BINARY_DIR}/lib/gusu/plugins/gusupython")

function(gusu_add_test target)
    add_executable(${target} ${ARGN})
    target_link_libraries(${target} PRIVATE gusucore)
    add_dependencies(${target} gusu_test_tool)
    add_test(NAME ${target} COMMAND ${target})
    set_tests_properties(${target} PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;XDG_CONFIG_HOME=${CMAKE_BINARY_DIR}/test-config/${target};GIT_OPTIONAL_LOCKS=0;APPDATA=${CMAKE_BINARY_DIR}/test-config/${target}/appdata;LOCALAPPDATA=${CMAKE_BINARY_DIR}/test-config/${target}/localappdata"
        TIMEOUT 120
        SKIP_RETURN_CODE 77
        LABELS "core"
    )
endfunction()

gusu_add_test(gusu_services_test gusu_services_test.cpp)
gusu_add_test(gusu_translations_test gusu_translations_test.cpp)
target_compile_definitions(gusu_translations_test PRIVATE
    GUSU_TRANSLATIONS_DIR="${CMAKE_SOURCE_DIR}/translations"
)
gusu_add_test(gusu_close_prompt_test gusu_close_prompt_test.cpp)
gusu_add_test(gusu_problems_test gusu_problems_test.cpp)
gusu_add_test(gusu_problems_projection_test gusu_problems_projection_test.cpp)
gusu_add_test(gusu_build_problems_test gusu_build_problems_test.cpp)
gusu_add_test(gusu_artifact_scanner_test gusu_artifact_scanner_test.cpp)
gusu_add_test(gusu_cmake_metadata_test gusu_cmake_metadata_test.cpp
    ${CMAKE_SOURCE_DIR}/plugins/ide/cpp/build/cmake/SuCmakeFileApi.cpp
    ${CMAKE_SOURCE_DIR}/plugins/ide/cpp/build/cmake/SuCmakeTestRegistry.cpp)
target_include_directories(gusu_cmake_metadata_test PRIVATE
    ${CMAKE_SOURCE_DIR}/plugins/ide/cpp/build/cmake)
gusu_add_test(gusu_cmake_file_model_test gusu_cmake_file_model_test.cpp
    ${CMAKE_SOURCE_DIR}/plugins/languages/cmake/SuCmakeFileModel.cpp)
target_include_directories(gusu_cmake_file_model_test PRIVATE
    ${CMAKE_SOURCE_DIR}/plugins/languages/cmake)
target_link_libraries(gusu_cmake_file_model_test PRIVATE treesittercmake)

gusu_add_test(gusu_cmake_sync_test gusu_cmake_sync_test.cpp TestProjectCreator.h
    ${CMAKE_SOURCE_DIR}/plugins/languages/cmake/SuCmakeFileModel.cpp
    ${CMAKE_SOURCE_DIR}/plugins/languages/cmake/SuCmakeProjectSync.cpp)
target_include_directories(gusu_cmake_sync_test PRIVATE
    ${CMAKE_SOURCE_DIR}/plugins/languages/cmake)
target_link_libraries(gusu_cmake_sync_test PRIVATE treesittercmake)
set_target_properties(gusu_cmake_sync_test PROPERTIES AUTOMOC ON)

gusu_add_test(gusu_cmake_sync_integration_test gusu_cmake_sync_integration_test.cpp TestProjectCreator.h
    ${CMAKE_SOURCE_DIR}/plugins/languages/cmake/SuCmakeFileModel.cpp
    ${CMAKE_SOURCE_DIR}/plugins/languages/cmake/SuCmakeProjectSync.cpp)
target_include_directories(gusu_cmake_sync_integration_test PRIVATE
    ${CMAKE_SOURCE_DIR}/plugins/languages/cmake)
target_link_libraries(gusu_cmake_sync_integration_test PRIVATE treesittercmake)
set_target_properties(gusu_cmake_sync_integration_test PROPERTIES AUTOMOC ON)
set_tests_properties(gusu_cmake_sync_integration_test PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 180)

gusu_add_test(gusu_cmake_sync_editor_test gusu_cmake_sync_editor_test.cpp TestProjectCreator.h
    ${CMAKE_SOURCE_DIR}/plugins/languages/cmake/SuCmakeFileModel.cpp
    ${CMAKE_SOURCE_DIR}/plugins/languages/cmake/SuCmakeProjectSync.cpp)
target_include_directories(gusu_cmake_sync_editor_test PRIVATE
    ${CMAKE_SOURCE_DIR}/plugins/languages/cmake)
target_compile_definitions(gusu_cmake_sync_editor_test PRIVATE
    GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}"
)
target_link_libraries(gusu_cmake_sync_editor_test PRIVATE treesittercmake gusuplugincontracts)
set_target_properties(gusu_cmake_sync_editor_test PROPERTIES AUTOMOC ON)
add_dependencies(gusu_cmake_sync_editor_test gscmakeeditor gsgenericeditor gseditorservice)

gusu_add_test(gusu_build_parser_test gusu_build_parser_test.cpp)
gusu_add_test(gusu_build_gate_test gusu_build_gate_test.cpp)
gusu_add_test(gusu_cmake_build_system_test gusu_cmake_build_system_test.cpp
    ${CMAKE_SOURCE_DIR}/plugins/ide/cpp/build/cmake/SuCppCMakeBuildSystem.cpp
    ${CMAKE_SOURCE_DIR}/plugins/ide/cpp/build/cmake/SuCmakeFileApi.cpp
    ${CMAKE_SOURCE_DIR}/plugins/ide/cpp/build/cmake/SuCmakeTestRegistry.cpp)
target_include_directories(gusu_cmake_build_system_test PRIVATE
    ${CMAKE_SOURCE_DIR}/plugins/ide/cpp/build/cmake)
target_link_libraries(gusu_cmake_build_system_test PRIVATE Qt6::Concurrent)
set_target_properties(gusu_cmake_build_system_test PROPERTIES AUTOMOC ON)

gusu_add_test(gusu_cargo_build_system_test gusu_cargo_build_system_test.cpp
    ${CMAKE_SOURCE_DIR}/plugins/ide/rust/build/cargo/SuCargoBuildSystem.cpp
    ${CMAKE_SOURCE_DIR}/plugins/ide/rust/build/cargo/SuCargoOutputParser.cpp
    ${CMAKE_SOURCE_DIR}/plugins/ide/rust/build/cargo/SuCargoTestRegistry.cpp)
target_include_directories(gusu_cargo_build_system_test PRIVATE
    ${CMAKE_SOURCE_DIR}/plugins/ide/rust/build/cargo)
target_link_libraries(gusu_cargo_build_system_test PRIVATE Qt6::Widgets)
set_target_properties(gusu_cargo_build_system_test PROPERTIES AUTOMOC ON)

gusu_add_test(gusu_meson_build_system_test gusu_meson_build_system_test.cpp
    ${CMAKE_SOURCE_DIR}/plugins/ide/cpp/build/meson/SuCppMesonBuildSystem.cpp
    ${CMAKE_SOURCE_DIR}/plugins/ide/cpp/build/meson/SuMesonIntrospect.cpp
    ${CMAKE_SOURCE_DIR}/plugins/ide/cpp/build/meson/SuMesonOutputParser.cpp)
target_include_directories(gusu_meson_build_system_test PRIVATE
    ${CMAKE_SOURCE_DIR}/plugins/ide/cpp/build/meson)
set_target_properties(gusu_meson_build_system_test PROPERTIES AUTOMOC ON)

gusu_add_test(gusu_make_build_system_test gusu_make_build_system_test.cpp
    ${CMAKE_SOURCE_DIR}/plugins/ide/cpp/build/make/SuCppMakeBuildSystem.cpp
    ${CMAKE_SOURCE_DIR}/plugins/ide/cpp/build/make/SuMakefile.cpp
    ${CMAKE_SOURCE_DIR}/plugins/ide/cpp/build/make/SuMakeOutputParser.cpp)
target_include_directories(gusu_make_build_system_test PRIVATE
    ${CMAKE_SOURCE_DIR}/plugins/ide/cpp/build/make)
set_target_properties(gusu_make_build_system_test PROPERTIES AUTOMOC ON)

gusu_add_test(gusu_meson_build_integration_test gusu_meson_build_integration_test.cpp
    ${CMAKE_SOURCE_DIR}/plugins/ide/cpp/build/meson/SuCppMesonBuildSystem.cpp
    ${CMAKE_SOURCE_DIR}/plugins/ide/cpp/build/meson/SuMesonIntrospect.cpp
    ${CMAKE_SOURCE_DIR}/plugins/ide/cpp/build/meson/SuMesonOutputParser.cpp)
target_include_directories(gusu_meson_build_integration_test PRIVATE
    ${CMAKE_SOURCE_DIR}/plugins/ide/cpp/build/meson)
set_target_properties(gusu_meson_build_integration_test PROPERTIES AUTOMOC ON)
set_tests_properties(gusu_meson_build_integration_test PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 240)

gusu_add_test(gusu_make_build_integration_test gusu_make_build_integration_test.cpp
    ${CMAKE_SOURCE_DIR}/plugins/ide/cpp/build/make/SuCppMakeBuildSystem.cpp
    ${CMAKE_SOURCE_DIR}/plugins/ide/cpp/build/make/SuMakefile.cpp
    ${CMAKE_SOURCE_DIR}/plugins/ide/cpp/build/make/SuMakeOutputParser.cpp)
target_include_directories(gusu_make_build_integration_test PRIVATE
    ${CMAKE_SOURCE_DIR}/plugins/ide/cpp/build/make)
set_target_properties(gusu_make_build_integration_test PROPERTIES AUTOMOC ON)
set_tests_properties(gusu_make_build_integration_test PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 240)

gusu_add_test(gusu_rust_project_plugins_test gusu_rust_project_plugins_test.cpp)
target_compile_definitions(gusu_rust_project_plugins_test PRIVATE
    GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}"
)
gusu_add_test(gusu_python_project_plugins_test gusu_python_project_plugins_test.cpp)
target_link_libraries(gusu_python_project_plugins_test PRIVATE QCW::qcw gusuplugincontracts)
target_compile_definitions(gusu_python_project_plugins_test PRIVATE
    GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}"
    GUSU_TRANSLATIONS_DIR="${CMAKE_SOURCE_DIR}/translations"
)
add_dependencies(gusu_python_project_plugins_test
    gspythonproject gspythonbuild gspythontoolchain gspythonanalyzer gscppcmakebuild)
gusu_add_test(gusu_python_highlighter_test gusu_python_highlighter_test.cpp
    ${CMAKE_SOURCE_DIR}/plugins/languages/python/pythoneditor/SuPythonHighlighter.cpp
    ${CMAKE_SOURCE_DIR}/plugins/languages/python/pythoneditor/SuPythonTreeSitterHighlighter.cpp)
target_include_directories(gusu_python_highlighter_test PRIVATE
    ${CMAKE_SOURCE_DIR}/plugins/languages/python/pythoneditor)
target_link_libraries(gusu_python_highlighter_test PRIVATE treesitterpython)
target_compile_definitions(gusu_python_highlighter_test PRIVATE
    GUSU_PYTHON_HIGHLIGHTS="${CMAKE_SOURCE_DIR}/plugins/languages/python/pythoneditor/treesitter/python/highlights.scm"
    GUSU_PYTHON_FOLDS="${CMAKE_SOURCE_DIR}/plugins/languages/python/pythoneditor/treesitter/python/folds.scm"
)
set_target_properties(gusu_python_highlighter_test PROPERTIES AUTOMOC ON)
gusu_add_test(gusu_python_interpreter_test gusu_python_interpreter_test.cpp
    ${CMAKE_SOURCE_DIR}/plugins/languages/python/analyzer/SuPythonRootDiscovery.cpp)
target_include_directories(gusu_python_interpreter_test PRIVATE
    ${CMAKE_SOURCE_DIR}/plugins/languages/python/common
    ${CMAKE_SOURCE_DIR}/plugins/languages/python/analyzer)
target_link_libraries(gusu_python_interpreter_test PRIVATE gusuPythonCommon)
set_target_properties(gusu_python_interpreter_test PROPERTIES AUTOMOC ON)
gusu_add_test(gusu_python_editor_plugin_test gusu_python_editor_plugin_test.cpp)
target_link_libraries(gusu_python_editor_plugin_test PRIVATE QCW::qcw gusuplugincontracts)
target_compile_definitions(gusu_python_editor_plugin_test PRIVATE
    GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}")
add_dependencies(gusu_python_editor_plugin_test gspythoneditor gsgenericeditor gseditorservice)
gusu_add_test(gusu_python_window_test gusu_python_window_test.cpp)
target_link_libraries(gusu_python_window_test PRIVATE QCW::qcw gusuplugincontracts gusuPythonCommon)
target_compile_definitions(gusu_python_window_test PRIVATE
    GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}"
    GUSU_TRANSLATIONS_DIR="${CMAKE_SOURCE_DIR}/translations")
add_dependencies(gusu_python_window_test
    gsgenericeditor gseditorservice gspythoneditor gspythonproject gspythonbuild gspythontoolchain
    gsoutline gsproblemsview gssearchresultsview gsvcschangesview gsvcshistoryview gsbuildconsole
    gsrunconsole gsexecutablesview gsbuildservice gspythonperspective gspythonrun gspythonprojectview gspythonwindow
    gstypehierarchyview)
gusu_add_test(gusu_python_run_config_test gusu_python_run_config_test.cpp TestProjectCreator.h
    ${CMAKE_SOURCE_DIR}/plugins/ide/python/run/SuPythonRunConfigurationDialog.cpp)
target_include_directories(gusu_python_run_config_test PRIVATE
    ${CMAKE_SOURCE_DIR}/plugins/ide/python/run
)
target_link_libraries(gusu_python_run_config_test PRIVATE
    QCW::qcw
    gusuplugincontracts
    gusuPythonCommon
)
target_compile_definitions(gusu_python_run_config_test PRIVATE
    GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}"
)
set_target_properties(gusu_python_run_config_test PROPERTIES AUTOMOC ON)
add_dependencies(gusu_python_run_config_test gsrunservice)
gusu_add_test(gusu_build_preferences_test gusu_build_preferences_test.cpp TestProjectCreator.h FakeBuildSystem.h)
set_target_properties(gusu_build_preferences_test PROPERTIES AUTOMOC ON)
gusu_add_test(gusu_build_steps_page_test gusu_build_steps_page_test.cpp TestProjectCreator.h)
set_target_properties(gusu_build_steps_page_test PROPERTIES AUTOMOC ON)
gusu_add_test(gusu_project_settings_dialog_test gusu_project_settings_dialog_test.cpp TestProjectCreator.h)
set_target_properties(gusu_project_settings_dialog_test PROPERTIES AUTOMOC ON)
gusu_add_test(gusu_launch_configuration_test gusu_launch_configuration_test.cpp TestProjectCreator.h)
set_target_properties(gusu_launch_configuration_test PROPERTIES AUTOMOC ON)
gusu_add_test(gusu_run_configuration_dialog_test gusu_run_configuration_dialog_test.cpp TestProjectCreator.h
    ${CMAKE_SOURCE_DIR}/plugins/executablesview/SuRunConfigurationDialog.cpp)
target_include_directories(gusu_run_configuration_dialog_test PRIVATE
    ${CMAKE_SOURCE_DIR}/plugins/executablesview)
set_target_properties(gusu_run_configuration_dialog_test PROPERTIES AUTOMOC ON)
gusu_add_test(gusu_process_runner_test gusu_process_runner_test.cpp)
gusu_add_test(gusu_process_registry_test gusu_process_registry_test.cpp)
gusu_add_test(gusu_processes_view_test gusu_processes_view_test.cpp)
gusu_add_test(gusu_process_status_widget_test gusu_process_status_widget_test.cpp)
target_compile_definitions(gusu_processes_view_test PRIVATE
    GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}"
)
target_link_libraries(gusu_processes_view_test PRIVATE gusuplugincontracts)
add_dependencies(gusu_processes_view_test gsprocessesview)
gusu_add_test(gusu_build_artifact_cmake_test gusu_build_artifact_cmake_test.cpp FakeBuildSystem.h TestProjectCreator.h
    ${CMAKE_SOURCE_DIR}/plugins/buildservice/SuBuildServiceImpl.cpp
    ${CMAKE_SOURCE_DIR}/plugins/ide/cpp/build/cmake/SuCmakeFileApi.cpp
    ${CMAKE_SOURCE_DIR}/plugins/ide/cpp/build/cmake/SuCmakeTestRegistry.cpp)
target_include_directories(gusu_build_artifact_cmake_test PRIVATE
    ${CMAKE_SOURCE_DIR}/plugins/buildservice
    ${CMAKE_SOURCE_DIR}/plugins/ide/cpp/build/cmake)
target_link_libraries(gusu_build_artifact_cmake_test PRIVATE Qt6::Concurrent)
set_target_properties(gusu_build_artifact_cmake_test PROPERTIES AUTOMOC ON)
gusu_add_test(gusu_build_artifact_test gusu_build_artifact_test.cpp FakeBuildSystem.h TestProjectCreator.h
    ${CMAKE_SOURCE_DIR}/plugins/buildservice/SuBuildServiceImpl.cpp)
target_include_directories(gusu_build_artifact_test PRIVATE ${CMAKE_SOURCE_DIR}/plugins/buildservice)
target_link_libraries(gusu_build_artifact_test PRIVATE Qt6::Concurrent)
set_target_properties(gusu_build_artifact_test PROPERTIES AUTOMOC ON)
gusu_add_test(gusu_build_manager_test gusu_build_manager_test.cpp FakeBuildSystem.h TestProjectCreator.h
    ${CMAKE_SOURCE_DIR}/plugins/buildservice/SuBuildServiceImpl.cpp)
target_include_directories(gusu_build_manager_test PRIVATE ${CMAKE_SOURCE_DIR}/plugins/buildservice)
target_link_libraries(gusu_build_manager_test PRIVATE Qt6::Concurrent)
set_target_properties(gusu_build_manager_test PROPERTIES AUTOMOC ON)
gusu_add_test(gusu_build_steps_test gusu_build_steps_test.cpp FakeBuildSystem.h TestProjectCreator.h
    ${CMAKE_SOURCE_DIR}/plugins/buildservice/SuBuildServiceImpl.cpp)
target_include_directories(gusu_build_steps_test PRIVATE ${CMAKE_SOURCE_DIR}/plugins/buildservice)
target_link_libraries(gusu_build_steps_test PRIVATE Qt6::Concurrent)
set_target_properties(gusu_build_steps_test PROPERTIES AUTOMOC ON)
gusu_add_test(gusu_executables_model_test gusu_executables_model_test.cpp
    ${CMAKE_SOURCE_DIR}/plugins/executablesview/SuExecutablesModel.cpp
    ${CMAKE_SOURCE_DIR}/plugins/executablesview/SuExecutablesProxyModel.cpp)
target_include_directories(gusu_executables_model_test PRIVATE
    ${CMAKE_SOURCE_DIR}/plugins/executablesview)
set_target_properties(gusu_executables_model_test PROPERTIES AUTOMOC ON)
gusu_add_test(gusu_table_model_test gusu_table_model_test.cpp)
gusu_add_test(gusu_view_defaults_test gusu_view_defaults_test.cpp)
target_compile_definitions(gusu_view_defaults_test PRIVATE
    GUSU_THEME_MAIN_CSS="${CMAKE_SOURCE_DIR}/themes/ui/QcwLight/main.css")
gusu_add_test(gusu_navigation_history_test gusu_navigation_history_test.cpp)
    gusu_add_test(gusu_navigation_window_test gusu_navigation_window_test.cpp)
gusu_add_test(gusu_workspace_test gusu_workspace_test.cpp)
gusu_add_test(gusu_project_test gusu_project_test.cpp TestProjectCreator.h)
gusu_add_test(gusu_project_proxy_test gusu_project_proxy_test.cpp)
set_target_properties(gusu_project_test PROPERTIES AUTOMOC ON)
gusu_add_test(gusu_project_manager_test gusu_project_manager_test.cpp TestProjectCreator.h)
set_target_properties(gusu_project_manager_test PROPERTIES AUTOMOC ON)
target_compile_definitions(gusu_project_manager_test PRIVATE
    GUSU_TRANSLATIONS_DIR="${CMAKE_SOURCE_DIR}/translations"
)
gusu_add_test(gusu_project_filter_test gusu_project_filter_test.cpp TestProjectCreator.h)
set_target_properties(gusu_project_filter_test PROPERTIES AUTOMOC ON)
target_compile_definitions(gusu_project_filter_test PRIVATE
    GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}"
)
add_dependencies(gusu_project_filter_test gsgenericeditor gsyamleditor)
gusu_add_test(gusu_project_link_test gusu_project_link_test.cpp TestProjectCreator.h)
set_target_properties(gusu_project_link_test PROPERTIES AUTOMOC ON)
gusu_add_test(gusu_document_test gusu_document_test.cpp)
gusu_add_test(gusu_text_encoding_test gusu_text_encoding_test.cpp TestProjectCreator.h)
set_target_properties(gusu_text_encoding_test PROPERTIES AUTOMOC ON)
gusu_add_test(gusu_diff_engine_test gusu_diff_engine_test.cpp)
gusu_add_test(gusu_vcs_status_parser_test gusu_vcs_status_parser_test.cpp
    ${CMAKE_SOURCE_DIR}/plugins/vcs/vcsservice/SuGitStatusParser.cpp)
target_include_directories(gusu_vcs_status_parser_test PRIVATE
    ${CMAKE_SOURCE_DIR}/plugins/vcs/vcsservice)
gusu_add_test(gusu_vcs_git_command_test gusu_vcs_git_command_test.cpp
    ${CMAKE_SOURCE_DIR}/plugins/vcs/vcsservice/SuGitCommand.cpp)
target_include_directories(gusu_vcs_git_command_test PRIVATE
    ${CMAKE_SOURCE_DIR}/plugins/vcs/vcsservice)
set_target_properties(gusu_vcs_git_command_test PROPERTIES AUTOMOC ON)
set_tests_properties(gusu_vcs_git_command_test PROPERTIES SKIP_RETURN_CODE 77)
gusu_add_test(gusu_vcs_discovery_test gusu_vcs_discovery_test.cpp
    ${CMAKE_SOURCE_DIR}/plugins/vcs/vcsservice/SuGitCommand.cpp
    ${CMAKE_SOURCE_DIR}/plugins/vcs/vcsservice/SuGitRepositoryDiscovery.cpp)
target_include_directories(gusu_vcs_discovery_test PRIVATE
    ${CMAKE_SOURCE_DIR}/plugins/vcs/vcsservice)
set_target_properties(gusu_vcs_discovery_test PROPERTIES AUTOMOC ON)
set_tests_properties(gusu_vcs_discovery_test PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
gusu_add_test(gusu_vcs_service_test gusu_vcs_service_test.cpp TestProjectCreator.h
    ${CMAKE_SOURCE_DIR}/plugins/vcs/vcsservice/SuVcsServiceImpl.cpp
    ${CMAKE_SOURCE_DIR}/plugins/vcs/vcsservice/SuGitCommand.cpp
    ${CMAKE_SOURCE_DIR}/plugins/vcs/vcsservice/SuGitStatusParser.cpp
    ${CMAKE_SOURCE_DIR}/plugins/vcs/vcsservice/SuGitRepositoryDiscovery.cpp)
target_include_directories(gusu_vcs_service_test PRIVATE
    ${CMAKE_SOURCE_DIR}/plugins/vcs/vcsservice)
set_target_properties(gusu_vcs_service_test PROPERTIES AUTOMOC ON)
set_tests_properties(gusu_vcs_service_test PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
gusu_add_test(gusu_vcs_content_test gusu_vcs_content_test.cpp TestProjectCreator.h
    ${CMAKE_SOURCE_DIR}/plugins/vcs/vcsservice/SuVcsServiceImpl.cpp
    ${CMAKE_SOURCE_DIR}/plugins/vcs/vcsservice/SuGitCommand.cpp
    ${CMAKE_SOURCE_DIR}/plugins/vcs/vcsservice/SuGitStatusParser.cpp
    ${CMAKE_SOURCE_DIR}/plugins/vcs/vcsservice/SuGitRepositoryDiscovery.cpp)
target_include_directories(gusu_vcs_content_test PRIVATE
    ${CMAKE_SOURCE_DIR}/plugins/vcs/vcsservice)
set_target_properties(gusu_vcs_content_test PROPERTIES AUTOMOC ON)
set_tests_properties(gusu_vcs_content_test PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 180)
gusu_add_test(gusu_vcs_operations_test gusu_vcs_operations_test.cpp TestProjectCreator.h
    ${CMAKE_SOURCE_DIR}/plugins/vcs/vcsservice/SuVcsServiceImpl.cpp
    ${CMAKE_SOURCE_DIR}/plugins/vcs/vcsservice/SuGitCommand.cpp
    ${CMAKE_SOURCE_DIR}/plugins/vcs/vcsservice/SuGitStatusParser.cpp
    ${CMAKE_SOURCE_DIR}/plugins/vcs/vcsservice/SuGitRepositoryDiscovery.cpp)
target_include_directories(gusu_vcs_operations_test PRIVATE
    ${CMAKE_SOURCE_DIR}/plugins/vcs/vcsservice)
set_target_properties(gusu_vcs_operations_test PROPERTIES AUTOMOC ON)
set_tests_properties(gusu_vcs_operations_test PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
gusu_add_test(gusu_vcs_repository_ui_test gusu_vcs_repository_ui_test.cpp TestProjectCreator.h
    ${CMAKE_SOURCE_DIR}/plugins/vcs/vcsservice/SuVcsServiceImpl.cpp
    ${CMAKE_SOURCE_DIR}/plugins/vcs/vcsservice/SuGitCommand.cpp
    ${CMAKE_SOURCE_DIR}/plugins/vcs/vcsservice/SuGitStatusParser.cpp
    ${CMAKE_SOURCE_DIR}/plugins/vcs/vcsservice/SuGitRepositoryDiscovery.cpp)
target_include_directories(gusu_vcs_repository_ui_test PRIVATE
    ${CMAKE_SOURCE_DIR}/plugins/vcs/vcsservice)
set_target_properties(gusu_vcs_repository_ui_test PROPERTIES AUTOMOC ON)
set_tests_properties(gusu_vcs_repository_ui_test PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
gusu_add_test(gusu_vcs_project_decoration_test gusu_vcs_project_decoration_test.cpp TestProjectCreator.h
    ${CMAKE_SOURCE_DIR}/plugins/ide/cpp/projectview/SuVcsProjectDecoration.cpp)
target_include_directories(gusu_vcs_project_decoration_test PRIVATE
    ${CMAKE_SOURCE_DIR}/plugins/ide/cpp/projectview)
set_target_properties(gusu_vcs_project_decoration_test PROPERTIES AUTOMOC ON)
gusu_add_test(gusu_vcs_editor_decoration_test gusu_vcs_editor_decoration_test.cpp
    ${CMAKE_SOURCE_DIR}/plugins/editorservice/SuVcsEditorDecoration.cpp)
target_include_directories(gusu_vcs_editor_decoration_test PRIVATE
    ${CMAKE_SOURCE_DIR}/plugins/editorservice)
target_compile_definitions(gusu_vcs_editor_decoration_test PRIVATE
    GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}"
)
set_target_properties(gusu_vcs_editor_decoration_test PROPERTIES AUTOMOC ON)
add_dependencies(gusu_vcs_editor_decoration_test gsgenericeditor)
gusu_add_test(gusu_vcs_changes_model_test gusu_vcs_changes_model_test.cpp)
gusu_add_test(gusu_vcs_changes_view_test gusu_vcs_changes_view_test.cpp
    ${CMAKE_SOURCE_DIR}/plugins/vcs/changesview/SuVcsChangesView.cpp)
target_include_directories(gusu_vcs_changes_view_test PRIVATE
    ${CMAKE_SOURCE_DIR}/plugins/vcs/changesview)
target_compile_definitions(gusu_vcs_changes_view_test PRIVATE
    GUSU_TRANSLATIONS_DIR="${CMAKE_SOURCE_DIR}/translations"
)
set_target_properties(gusu_vcs_changes_view_test PROPERTIES AUTOMOC ON)
gusu_add_test(gusu_vcs_commit_dialog_test gusu_vcs_commit_dialog_test.cpp)
gusu_add_test(gusu_vcs_diff_view_test gusu_vcs_diff_view_test.cpp)
gusu_add_test(gusu_vcs_history_view_test gusu_vcs_history_view_test.cpp
    ${CMAKE_SOURCE_DIR}/plugins/vcs/historyview/SuVcsCommitFilesModel.cpp
    ${CMAKE_SOURCE_DIR}/plugins/vcs/historyview/SuVcsHistoryModel.cpp
    ${CMAKE_SOURCE_DIR}/plugins/vcs/historyview/SuVcsHistoryView.cpp)
target_include_directories(gusu_vcs_history_view_test PRIVATE
    ${CMAKE_SOURCE_DIR}/plugins/vcs/historyview)
set_target_properties(gusu_vcs_history_view_test PROPERTIES AUTOMOC ON)
gusu_add_test(gusu_dap_client_test gusu_dap_client_test.cpp)
gusu_add_test(gusu_dap_gdb_test gusu_dap_gdb_test.cpp)
set_tests_properties(gusu_dap_gdb_test PROPERTIES RUN_SERIAL TRUE TIMEOUT 60 SKIP_RETURN_CODE 77)
gusu_add_test(gusu_debug_gdb_service_test gusu_debug_gdb_service_test.cpp)
set_tests_properties(gusu_debug_gdb_service_test PROPERTIES RUN_SERIAL TRUE TIMEOUT 60 SKIP_RETURN_CODE 77)

gusu_add_test(gusu_debug_lldb_service_test gusu_debug_lldb_service_test.cpp)
set_tests_properties(gusu_debug_lldb_service_test PROPERTIES RUN_SERIAL TRUE TIMEOUT 60 SKIP_RETURN_CODE 77)
target_compile_definitions(gusu_debug_lldb_service_test PRIVATE
    GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}"
)
target_link_libraries(gusu_debug_lldb_service_test PRIVATE gusuplugincontracts)
add_dependencies(gusu_debug_lldb_service_test gsdebugservice)
gusu_add_test(gusu_rust_debug_test gusu_rust_debug_test.cpp)
set_tests_properties(gusu_rust_debug_test PROPERTIES RUN_SERIAL TRUE TIMEOUT 120 SKIP_RETURN_CODE 77)
target_compile_definitions(gusu_rust_debug_test PRIVATE
    GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}"
)
target_link_libraries(gusu_rust_debug_test PRIVATE gusuplugincontracts)
add_dependencies(gusu_rust_debug_test gsdebugservice)
gusu_add_test(gusu_rust_debug_window_test gusu_rust_debug_window_test.cpp)
set_tests_properties(gusu_rust_debug_window_test PROPERTIES RUN_SERIAL TRUE TIMEOUT 120 SKIP_RETURN_CODE 77)
target_compile_definitions(gusu_rust_debug_window_test PRIVATE
    GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}"
)
target_link_libraries(gusu_rust_debug_window_test PRIVATE gusuplugincontracts)
add_dependencies(gusu_rust_debug_window_test
    gsgenericeditor gseditorservice gsrusteditor gsoutline gsproblemsview gssearchresultsview
    gsvcschangesview gsvcshistoryview gsbuildconsole gsrunconsole gsexecutablesview
    gsrustperspective gsrustprojectview gsrustwindow gsdebugservice gsdebugview gsvariablesview
    gsregistersview gsbreakpointsview gsdebugconsole gsrustdebugperspective
)
target_compile_definitions(gusu_debug_gdb_service_test PRIVATE
    GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}"
)
target_link_libraries(gusu_debug_gdb_service_test PRIVATE gusuplugincontracts)
add_dependencies(gusu_debug_gdb_service_test gsdebugservice)

gusu_add_test(gusu_debug_session_test gusu_debug_session_test.cpp)
gusu_add_test(gusu_breakpoint_manager_test gusu_breakpoint_manager_test.cpp)
target_compile_definitions(gusu_dap_client_test PRIVATE
    GUSU_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)
target_compile_definitions(gusu_debug_session_test PRIVATE
    GUSU_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)
gusu_add_test(gusu_diff_view_test gusu_diff_view_test.cpp)
gusu_add_test(gusu_lsp_frame_parser_test gusu_lsp_frame_parser_test.cpp)
gusu_add_test(gusu_lsp_conversions_test gusu_lsp_conversions_test.cpp)
gusu_add_test(gusu_lsp_editor_support_test gusu_lsp_editor_support_test.cpp)
gusu_add_test(gusu_lsp_root_discovery_test gusu_lsp_root_discovery_test.cpp
    ${CMAKE_SOURCE_DIR}/plugins/languages/cpp/clangd/SuClangdRootDiscovery.cpp)
target_include_directories(gusu_lsp_root_discovery_test PRIVATE
    ${CMAKE_SOURCE_DIR}/plugins/languages/cpp/clangd)
gusu_add_test(gusu_file_type_registry_test gusu_file_type_registry_test.cpp)
gusu_add_test(gusu_editor_test gusu_editor_test.cpp)
gusu_add_test(gusu_editor_editing_test gusu_editor_editing_test.cpp)
gusu_add_test(gusu_vim_test gusu_vim_test.cpp)
gusu_add_test(gusu_occurrences_test gusu_occurrences_test.cpp)
gusu_add_test(gusu_format_on_save_test gusu_format_on_save_test.cpp)
target_compile_definitions(gusu_format_on_save_test PRIVATE
    GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}")
gusu_add_test(gusu_editor_settings_test gusu_editor_settings_test.cpp
    ${CMAKE_SOURCE_DIR}/plugins/editorservice/SuEditorPreferencesPage.cpp
    ${CMAKE_SOURCE_DIR}/plugins/editorservice/SuEditorAppearancePreferencesPage.cpp
    ${CMAKE_SOURCE_DIR}/plugins/editorservice/SuProjectEncodingPreferencesPage.cpp
    ${CMAKE_SOURCE_DIR}/plugins/ide/cpp/cppsupport/SuCppFileHeaderPreferencesPage.cpp
    ${CMAKE_SOURCE_DIR}/plugins/languages/cpp/cppeditor/SuCppEditorPreferencesPage.cpp
    ${CMAKE_SOURCE_DIR}/plugins/languages/cpp/clangd/SuClangdPreferencesPage.cpp
    ${CMAKE_SOURCE_DIR}/plugins/languages/cpp/clangd/SuClangdSettings.cpp
    ${CMAKE_SOURCE_DIR}/plugins/vcs/vcsservice/SuVcsColorsPreferencesPage.cpp)
target_compile_definitions(gusu_editor_settings_test PRIVATE
    GUSU_TRANSLATIONS_DIR="${CMAKE_SOURCE_DIR}/translations"
)
target_include_directories(gusu_editor_settings_test PRIVATE
    ${CMAKE_SOURCE_DIR}/plugins/editorservice
    ${CMAKE_SOURCE_DIR}/plugins/ide/cpp/cppsupport
    ${CMAKE_SOURCE_DIR}/plugins/languages/cpp/cppeditor
    ${CMAKE_SOURCE_DIR}/plugins/languages/cpp/clangd
    ${CMAKE_SOURCE_DIR}/plugins/vcs/vcsservice)
gusu_add_test(gusu_compiler_preferences_test gusu_compiler_preferences_test.cpp
    ${CMAKE_SOURCE_DIR}/plugins/ide/cpp/toolchain/SuCompilerPreferencesPage.cpp)
target_include_directories(gusu_compiler_preferences_test PRIVATE
    ${CMAKE_SOURCE_DIR}/plugins/ide/cpp/toolchain)
gusu_add_test(gusu_debugger_preferences_test gusu_debugger_preferences_test.cpp)
gusu_add_test(gusu_rust_toolchain_preferences_test gusu_rust_toolchain_preferences_test.cpp
    ${CMAKE_SOURCE_DIR}/plugins/ide/rust/toolchain/SuRustToolchainPreferencesPage.cpp)
target_include_directories(gusu_rust_toolchain_preferences_test PRIVATE
    ${CMAKE_SOURCE_DIR}/plugins/ide/rust/toolchain)
gusu_add_test(gusu_cpp_file_pair_test gusu_cpp_file_pair_test.cpp
    ${CMAKE_SOURCE_DIR}/plugins/languages/cpp/cppeditor/SuCppFilePair.cpp)
target_include_directories(gusu_cpp_file_pair_test PRIVATE
    ${CMAKE_SOURCE_DIR}/plugins/languages/cpp/cppeditor)
gusu_add_test(gusu_cpp_include_updater_test gusu_cpp_include_updater_test.cpp
    ${CMAKE_SOURCE_DIR}/plugins/languages/cpp/cppeditor/SuCppIncludeUpdater.cpp)
target_include_directories(gusu_cpp_include_updater_test PRIVATE
    ${CMAKE_SOURCE_DIR}/plugins/languages/cpp/cppeditor)
gusu_add_test(gusu_cpp_new_file_test gusu_cpp_new_file_test.cpp
    ${CMAKE_SOURCE_DIR}/plugins/ide/cpp/window/SuCppNewFile.cpp
    ${CMAKE_SOURCE_DIR}/plugins/ide/cpp/window/SuCppNewFileDialog.cpp)
target_include_directories(gusu_cpp_new_file_test PRIVATE
    ${CMAKE_SOURCE_DIR}/plugins/ide/cpp/window
    ${CMAKE_SOURCE_DIR}/plugins/ide/cpp/common)
target_link_libraries(gusu_cpp_new_file_test PRIVATE gscppcommon gusuplugincontracts)
gusu_add_test(gusu_text_viewer_test gusu_text_viewer_test.cpp)
gusu_add_test(gusu_overview_ruler_test gusu_overview_ruler_test.cpp)
gusu_add_test(gusu_selection_topic_test gusu_selection_topic_test.cpp)
gusu_add_test(gusu_completion_test gusu_completion_test.cpp)
gusu_add_test(gusu_outline_model_test gusu_outline_model_test.cpp
    ${CMAKE_SOURCE_DIR}/plugins/searchservice/SuFindInFilesEngine.cpp
    ${CMAKE_SOURCE_DIR}/plugins/outline/SuOutlineFilterDialog.cpp)
target_include_directories(gusu_outline_model_test PRIVATE
    ${CMAKE_SOURCE_DIR}/plugins/outline)
gusu_add_test(gusu_find_in_files_engine_test gusu_find_in_files_engine_test.cpp
    ${CMAKE_SOURCE_DIR}/plugins/searchservice/SuFindInFilesEngine.cpp)
target_include_directories(gusu_find_in_files_engine_test PRIVATE
    ${CMAKE_SOURCE_DIR}/plugins/searchservice)
set_target_properties(gusu_find_in_files_engine_test PROPERTIES AUTOMOC ON)
target_link_libraries(gusu_find_in_files_engine_test PRIVATE Qt6::Concurrent)


gusu_add_test(gusu_search_result_applier_test gusu_search_result_applier_test.cpp)

gusu_add_test(gusu_search_results_model_test gusu_search_results_model_test.cpp
    ${CMAKE_SOURCE_DIR}/plugins/searchresultsview/SuSearchResultsModel.cpp)
target_include_directories(gusu_search_results_model_test PRIVATE
    ${CMAKE_SOURCE_DIR}/plugins/searchresultsview)
set_target_properties(gusu_search_results_model_test PROPERTIES AUTOMOC ON)
gusu_add_test(gusu_search_results_view_test gusu_search_results_view_test.cpp
    ${CMAKE_SOURCE_DIR}/plugins/searchresultsview/SuSearchResultsModel.cpp
    ${CMAKE_SOURCE_DIR}/plugins/searchresultsview/SuSearchResultsView.cpp)
target_include_directories(gusu_search_results_view_test PRIVATE
    ${CMAKE_SOURCE_DIR}/plugins/searchresultsview)
set_target_properties(gusu_search_results_view_test PROPERTIES AUTOMOC ON)
gusu_add_test(gusu_type_hierarchy_view_test gusu_type_hierarchy_view_test.cpp
    ${CMAKE_SOURCE_DIR}/plugins/typehierarchy/SuTypeHierarchyModel.cpp
    ${CMAKE_SOURCE_DIR}/plugins/typehierarchy/SuTypeHierarchyView.cpp)
target_compile_definitions(gusu_type_hierarchy_view_test PRIVATE
    GUSU_TRANSLATIONS_DIR="${CMAKE_SOURCE_DIR}/translations")
target_include_directories(gusu_type_hierarchy_view_test PRIVATE
    ${CMAKE_SOURCE_DIR}/plugins/typehierarchy
    ${CMAKE_SOURCE_DIR}/plugins/contracts)
target_link_libraries(gusu_type_hierarchy_view_test PRIVATE gusuplugincontracts)
set_target_properties(gusu_type_hierarchy_view_test PROPERTIES AUTOMOC ON)
gusu_add_test(gusu_run_service_test gusu_run_service_test.cpp
    ${CMAKE_SOURCE_DIR}/plugins/runservice/SuRunServiceImpl.cpp)
target_include_directories(gusu_run_service_test PRIVATE ${CMAKE_SOURCE_DIR}/plugins/runservice)
target_link_libraries(gusu_run_service_test PRIVATE gusuplugincontracts)
set_target_properties(gusu_run_service_test PROPERTIES AUTOMOC ON)
gusu_add_test(gusu_run_console_test gusu_run_console_test.cpp
    ${CMAKE_SOURCE_DIR}/plugins/runservice/SuRunServiceImpl.cpp
    ${CMAKE_SOURCE_DIR}/plugins/console/runconsole/SuRunConsole.cpp
    ${CMAKE_SOURCE_DIR}/plugins/console/runconsole/SuRunConsoleHost.cpp)
target_include_directories(gusu_run_console_test PRIVATE
    ${CMAKE_SOURCE_DIR}/plugins/runservice
    ${CMAKE_SOURCE_DIR}/plugins/console/runconsole)
target_link_libraries(gusu_run_console_test PRIVATE gusuplugincontracts)
set_target_properties(gusu_run_console_test PROPERTIES AUTOMOC ON)
gusu_add_test(gusu_console_test gusu_console_test.cpp)
target_compile_definitions(gusu_console_test PRIVATE
    GUSU_TRANSLATIONS_DIR="${CMAKE_SOURCE_DIR}/translations"
)

# The C++ Outline row text; its source lives in the editor plugin, so the test compiles it.
gusu_add_test(gusu_cpp_outline_display_test gusu_cpp_outline_display_test.cpp
    ${CMAKE_SOURCE_DIR}/plugins/languages/cpp/cppeditor/SuCppOutlineDisplay.cpp)
target_include_directories(gusu_cpp_outline_display_test PRIVATE
    ${CMAKE_SOURCE_DIR}/plugins/languages/cpp/cppeditor)
gusu_add_test(gusu_editor_lifecycle_test gusu_editor_lifecycle_test.cpp)
gusu_add_test(gusu_project_file_operations_test gusu_project_file_operations_test.cpp)
gusu_add_test(gusu_window_new_menu_test gusu_window_new_menu_test.cpp)
gusu_add_test(gusu_help_test gusu_help_test.cpp)
target_link_libraries(gusu_help_test PRIVATE QCW::qcw gusuplugincontracts)
target_compile_definitions(gusu_help_test PRIVATE
    GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}")
add_dependencies(gusu_help_test gsgenericeditor)
gusu_add_test(gusu_welcome_page_test gusu_welcome_page_test.cpp)
target_link_libraries(gusu_welcome_page_test PRIVATE QCW::qcw gusuplugincontracts)
target_compile_definitions(gusu_welcome_page_test PRIVATE
    GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}")
add_dependencies(gusu_welcome_page_test gsgenericeditor)
gusu_add_test(gusu_app_icon_test gusu_app_icon_test.cpp)
target_link_libraries(gusu_app_icon_test PRIVATE QCW::qcw)
gusu_add_test(gusu_workspace_settings_test gusu_workspace_settings_test.cpp)
gusu_add_test(gusu_bool_utils_test gusu_bool_utils_test.cpp)
gusu_add_test(gusu_contracts_test gusu_contracts_test.cpp)
gusu_add_test(gusu_icons_test gusu_icons_test.cpp)
target_link_libraries(gusu_contracts_test PRIVATE gusuplugincontracts)

# The Problems model lives in the view plugin; compile it into the test instead of linking a
# plugin module, so the test exercises the real class without a plugin loader.
add_executable(gusu_problems_model_test
    gusu_problems_model_test.cpp
    ${CMAKE_SOURCE_DIR}/plugins/problemsview/SuProblemsModel.cpp
)
target_include_directories(gusu_problems_model_test PRIVATE ${CMAKE_SOURCE_DIR}/plugins/problemsview)
set_target_properties(gusu_problems_model_test PROPERTIES AUTOMOC ON)
target_link_libraries(gusu_problems_model_test PRIVATE gusucore)

add_test(NAME gusu_problems_model_test COMMAND gusu_problems_model_test)
set_tests_properties(gusu_problems_model_test PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;XDG_CONFIG_HOME=${CMAKE_BINARY_DIR}/test-config/gusu_problems_model_test;APPDATA=${CMAKE_BINARY_DIR}/test-config/gusu_problems_model_test/appdata;LOCALAPPDATA=${CMAKE_BINARY_DIR}/test-config/gusu_problems_model_test/localappdata"
    TIMEOUT 120
    LABELS "core"
)

# These plugin/editor tests used to sit behind one broad if(UNIX). Plugin file names now come
# from TestPluginPaths, native/tool fixtures come from TestTools, and a test that needs an
# external host tool returns 77, so Windows registers the same coverage as Linux.
    gusu_add_test(gusu_outline_view_test gusu_outline_view_test.cpp)
    target_compile_definitions(gusu_outline_view_test PRIVATE
        GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}"
    )
    add_dependencies(gusu_outline_view_test gsoutline)

    gusu_add_test(gusu_cpp_outline_test gusu_cpp_outline_test.cpp)
    target_compile_definitions(gusu_cpp_outline_test PRIVATE
        GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}"
    )
    target_include_directories(gusu_cpp_outline_test PRIVATE
        ${CMAKE_SOURCE_DIR}/plugins/languages/cpp/cppeditor
        ${CMAKE_SOURCE_DIR}/plugins/contracts)
    add_dependencies(gusu_cpp_outline_test gscppeditor)

    gusu_add_test(gusu_cpp_outline_clangd_test gusu_cpp_outline_clangd_test.cpp)
    target_compile_definitions(gusu_cpp_outline_clangd_test PRIVATE
        GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}"
        GUSU_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
    )
    add_dependencies(gusu_cpp_outline_clangd_test gscppeditor gscppclangd)
    set_tests_properties(gusu_cpp_outline_clangd_test PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 90)

    gusu_add_test(gusu_search_plugin_test gusu_search_plugin_test.cpp TestProjectCreator.h)
    target_compile_definitions(gusu_search_plugin_test PRIVATE
        GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}"
    )
    target_include_directories(gusu_search_plugin_test PRIVATE
        ${CMAKE_SOURCE_DIR}/plugins/searchservice
    )
    target_link_libraries(gusu_search_plugin_test PRIVATE gusuplugincontracts)
    add_dependencies(gusu_search_plugin_test
        gssearchservice gssearchresultsview gscppprojectview gsoutline gsproblemsview gsbuildconsole
        gsexecutablesview gsrunconsole gscppperspective gscppwindow gseditorservice gsgenericeditor
    )

    gusu_add_test(gusu_problems_view_test gusu_problems_view_test.cpp)
    target_compile_definitions(gusu_problems_view_test PRIVATE
        GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}"
    )
    target_include_directories(gusu_problems_view_test PRIVATE
        ${CMAKE_SOURCE_DIR}/plugins/problemsview
    )
    add_dependencies(gusu_problems_view_test gsproblemsview)

    gusu_add_test(gusu_service_plugins_test gusu_service_plugins_test.cpp)
    target_compile_definitions(gusu_service_plugins_test PRIVATE
        GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}"
    )
    add_dependencies(gusu_service_plugins_test gsbuildservice gseditorservice gscppclangd gsrunservice gsvcsservice)

    gusu_add_test(gusu_preferences_tree_test gusu_preferences_tree_test.cpp)
    target_compile_definitions(gusu_preferences_tree_test PRIVATE
        GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}"
    )
    add_dependencies(gusu_preferences_tree_test
        gseditorservice gscppclangd gscppsupport gscppeditor gscpptoolchain
        gscppcmakebuild gscppmesonbuild gscppmakebuild gscargobuild gsrusttoolchain gsvcsservice)

    gusu_add_test(gusu_editor_service_test gusu_editor_service_test.cpp)
    target_compile_definitions(gusu_editor_service_test PRIVATE
        GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}"
    )
    target_link_libraries(gusu_editor_service_test PRIVATE gusuplugincontracts)
    add_dependencies(gusu_editor_service_test gsgenericeditor)
    add_executable(gusu_fake_lsp fake_lsp/main.cpp)
    target_link_libraries(gusu_fake_lsp PRIVATE Qt6::Core)

    gusu_add_test(gusu_python_debug_test gusu_python_debug_test.cpp)
    target_compile_definitions(gusu_python_debug_test PRIVATE
        GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}"
        GUSU_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
    )
    target_link_libraries(gusu_python_debug_test PRIVATE QCW::qcw gusuplugincontracts)
    add_dependencies(gusu_python_debug_test gsdebugservice)
    gusu_add_test(gusu_python_analyzer_integration_test gusu_python_analyzer_integration_test.cpp)
    target_compile_definitions(gusu_python_analyzer_integration_test PRIVATE
        GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}"
        GUSU_FAKE_LSP="$<TARGET_FILE:gusu_fake_lsp>"
    )
    add_dependencies(gusu_python_analyzer_integration_test gusu_fake_lsp gspythonanalyzer)
    set_tests_properties(gusu_python_analyzer_integration_test PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 60)
    gusu_add_test(gusu_lsp_client_integration_test gusu_lsp_client_integration_test.cpp)
    target_compile_definitions(gusu_lsp_client_integration_test PRIVATE
        GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}"
        GUSU_FAKE_LSP="$<TARGET_FILE:gusu_fake_lsp>"
    )
    add_dependencies(gusu_lsp_client_integration_test gusu_fake_lsp gscppclangd)
    gusu_add_test(gusu_lsp_crash_test gusu_lsp_crash_test.cpp)
    target_compile_definitions(gusu_lsp_crash_test PRIVATE
        GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}"
        GUSU_FAKE_LSP="$<TARGET_FILE:gusu_fake_lsp>"
    )
    add_dependencies(gusu_lsp_crash_test gusu_fake_lsp gscppclangd)

    gusu_add_test(gusu_cpp_outline_metadata_test gusu_cpp_outline_metadata_test.cpp
        ${CMAKE_SOURCE_DIR}/plugins/languages/cpp/cppeditor/SuCppOutlineMetadata.cpp
        ${CMAKE_SOURCE_DIR}/plugins/languages/cpp/cppeditor/SuCppTreeSitter.cpp)
    target_include_directories(gusu_cpp_outline_metadata_test PRIVATE
        ${CMAKE_SOURCE_DIR}/plugins/languages/cpp/cppeditor)
    target_link_libraries(gusu_cpp_outline_metadata_test PRIVATE treesitterruntime treesittercpp)
    gusu_add_test(gusu_cpp_outline_header_cache_test gusu_cpp_outline_header_cache_test.cpp
        ${CMAKE_SOURCE_DIR}/plugins/languages/cpp/cppeditor/SuCppOutlineHeaderCache.cpp
        ${CMAKE_SOURCE_DIR}/plugins/languages/cpp/cppeditor/SuCppOutlineMetadata.cpp
        ${CMAKE_SOURCE_DIR}/plugins/languages/cpp/cppeditor/SuCppTreeSitter.cpp)
    target_include_directories(gusu_cpp_outline_header_cache_test PRIVATE
        ${CMAKE_SOURCE_DIR}/plugins/languages/cpp/cppeditor)
    target_link_libraries(gusu_cpp_outline_header_cache_test PRIVATE treesitterruntime treesittercpp)
    gusu_add_test(gusu_syntax_tree_test gusu_syntax_tree_test.cpp)
    target_link_libraries(gusu_syntax_tree_test PRIVATE treesittercpp)
    gusu_add_test(gusu_document_syntax_test gusu_document_syntax_test.cpp)
    target_link_libraries(gusu_document_syntax_test PRIVATE treesittercpp)
    gusu_add_test(gusu_folding_test gusu_folding_test.cpp)
    target_link_libraries(gusu_folding_test PRIVATE treesittercpp)
    target_compile_definitions(gusu_folding_test PRIVATE
        GUSU_CPP_FOLDS="${CMAKE_SOURCE_DIR}/plugins/languages/cpp/cppeditor/treesitter/cpp/folds.scm")
    gusu_add_test(gusu_tree_sitter_capture_test gusu_tree_sitter_capture_test.cpp)
    target_compile_definitions(gusu_tree_sitter_capture_test PRIVATE
        GUSU_CPP_HIGHLIGHTS="${CMAKE_SOURCE_DIR}/plugins/languages/cpp/cppeditor/treesitter/cpp/highlights.scm")
    add_executable(gusu_highlight_bench gusu_highlight_bench.cpp
        ${CMAKE_SOURCE_DIR}/plugins/languages/cpp/cppeditor/SuCppTreeSitter.cpp)
    target_include_directories(gusu_highlight_bench PRIVATE
        ${CMAKE_SOURCE_DIR}/plugins/languages/cpp/cppeditor)
    target_link_libraries(gusu_highlight_bench PRIVATE gusucore treesittercpp)
    target_compile_definitions(gusu_highlight_bench PRIVATE
        GUSU_CPP_HIGHLIGHTS="${CMAKE_SOURCE_DIR}/plugins/languages/cpp/cppeditor/treesitter/cpp/highlights.scm"
        GUSU_CPP_FOLDS="${CMAKE_SOURCE_DIR}/plugins/languages/cpp/cppeditor/treesitter/cpp/folds.scm")
    set_target_properties(gusu_highlight_bench PROPERTIES AUTOMOC ON)
    add_executable(gusu_editor_open_bench gusu_editor_open_bench.cpp)
    target_link_libraries(gusu_editor_open_bench PRIVATE gusucore)
    target_compile_definitions(gusu_editor_open_bench PRIVATE
        GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}")
    add_dependencies(gusu_editor_open_bench gscppeditor gsgenericeditor gseditorservice gscppsupport gsjsoneditor gsyamleditor)
    set_target_properties(gusu_editor_open_bench PROPERTIES AUTOMOC ON)
    gusu_add_test(gusu_tree_sitter_highlighter_test gusu_tree_sitter_highlighter_test.cpp)
    target_link_libraries(gusu_tree_sitter_highlighter_test PRIVATE treesittercpp)
    target_compile_definitions(gusu_tree_sitter_highlighter_test PRIVATE
        GUSU_CPP_HIGHLIGHTS="${CMAKE_SOURCE_DIR}/plugins/languages/cpp/cppeditor/treesitter/cpp/highlights.scm")
    gusu_add_test(gusu_cpp_highlighter_test gusu_cpp_highlighter_test.cpp
        ${CMAKE_SOURCE_DIR}/plugins/languages/cpp/cppeditor/SuCppHighlighter.cpp)
    target_include_directories(gusu_cpp_highlighter_test PRIVATE
        ${CMAKE_SOURCE_DIR}/plugins/languages/cpp/cppeditor)
    set_target_properties(gusu_cpp_highlighter_test PROPERTIES AUTOMOC ON)
    gusu_add_test(gusu_yaml_highlighter_test gusu_yaml_highlighter_test.cpp
        ${CMAKE_SOURCE_DIR}/plugins/languages/yaml/SuYamlHighlighter.cpp)
    target_include_directories(gusu_yaml_highlighter_test PRIVATE
        ${CMAKE_SOURCE_DIR}/plugins/languages/yaml)
    set_target_properties(gusu_yaml_highlighter_test PROPERTIES AUTOMOC ON)
    gusu_add_test(gusu_meson_editor_plugin_test gusu_meson_editor_plugin_test.cpp)
    target_link_libraries(gusu_meson_editor_plugin_test PRIVATE QCW::qcw gusuplugincontracts)
    target_compile_definitions(gusu_meson_editor_plugin_test PRIVATE
        GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}")
    add_dependencies(gusu_meson_editor_plugin_test gsmesoneditor gsgenericeditor gseditorservice)


    gusu_add_test(gusu_make_editor_plugin_test gusu_make_editor_plugin_test.cpp)
    target_link_libraries(gusu_make_editor_plugin_test PRIVATE QCW::qcw gusuplugincontracts)
    target_compile_definitions(gusu_make_editor_plugin_test PRIVATE
        GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}")
    add_dependencies(gusu_make_editor_plugin_test gsmakeeditor gsgenericeditor gseditorservice)
    gusu_add_test(gusu_rust_project_restore_test gusu_rust_project_restore_test.cpp)
    target_link_libraries(gusu_rust_project_restore_test PRIVATE QCW::qcw)
    target_compile_definitions(gusu_rust_project_restore_test PRIVATE
        GUSU_PLUGIN_DIR="${GUSU_RUST_PLUGIN_DIR}")
    add_dependencies(gusu_rust_project_restore_test gsrustproject)
    gusu_add_test(gusu_toml_highlighter_test gusu_toml_highlighter_test.cpp)
    target_link_libraries(gusu_toml_highlighter_test PRIVATE treesittertoml)
    target_compile_definitions(gusu_toml_highlighter_test PRIVATE
        GUSU_TOML_HIGHLIGHTS="${CMAKE_SOURCE_DIR}/plugins/languages/toml/treesitter/toml/highlights.scm"
        GUSU_TOML_FOLDS="${CMAKE_SOURCE_DIR}/plugins/languages/toml/treesitter/toml/folds.scm"
    )
    gusu_add_test(gusu_rust_highlighter_test gusu_rust_highlighter_test.cpp
        ${CMAKE_SOURCE_DIR}/plugins/languages/rust/rusteditor/SuRustTreeSitterHighlighter.cpp)
    target_include_directories(gusu_rust_highlighter_test PRIVATE
        ${CMAKE_SOURCE_DIR}/plugins/languages/rust/rusteditor)
    target_link_libraries(gusu_rust_highlighter_test PRIVATE treesitterrust)
    target_compile_definitions(gusu_rust_highlighter_test PRIVATE
        GUSU_RUST_HIGHLIGHTS="${CMAKE_SOURCE_DIR}/plugins/languages/rust/rusteditor/treesitter/rust/highlights.scm"
        GUSU_RUST_FOLDS="${CMAKE_SOURCE_DIR}/plugins/languages/rust/rusteditor/treesitter/rust/folds.scm"
    )
    gusu_add_test(gusu_rust_lexical_highlighter_test gusu_rust_lexical_highlighter_test.cpp
        ${CMAKE_SOURCE_DIR}/plugins/languages/rust/rusteditor/SuRustHighlighter.cpp)
    target_include_directories(gusu_rust_lexical_highlighter_test PRIVATE
        ${CMAKE_SOURCE_DIR}/plugins/languages/rust/rusteditor)
    set_target_properties(gusu_rust_lexical_highlighter_test PROPERTIES AUTOMOC ON)
    gusu_add_test(gusu_rust_editor_plugin_test gusu_rust_editor_plugin_test.cpp)
    target_link_libraries(gusu_rust_editor_plugin_test PRIVATE QCW::qcw gusuplugincontracts)
    target_compile_definitions(gusu_rust_editor_plugin_test PRIVATE
        GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}")
    add_dependencies(gusu_rust_editor_plugin_test gsrusteditor gsgenericeditor gseditorservice)
    gusu_add_test(gusu_rust_analyzer_root_discovery_test gusu_rust_analyzer_root_discovery_test.cpp
        ${CMAKE_SOURCE_DIR}/plugins/languages/rust/analyzer/SuRustAnalyzerRootDiscovery.cpp)
    target_include_directories(gusu_rust_analyzer_root_discovery_test PRIVATE
        ${CMAKE_SOURCE_DIR}/plugins/languages/rust/analyzer)
    gusu_add_test(gusu_rust_analyzer_integration_test gusu_rust_analyzer_integration_test.cpp)
    target_link_libraries(gusu_rust_analyzer_integration_test PRIVATE QCW::qcw gusuplugincontracts)
    target_compile_definitions(gusu_rust_analyzer_integration_test PRIVATE
        GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}")
    add_dependencies(gusu_rust_analyzer_integration_test gsrustanalyzer)
    gusu_add_test(gusu_rust_lsp_outline_test gusu_rust_lsp_outline_test.cpp)
target_link_libraries(gusu_rust_lsp_outline_test PRIVATE QCW::qcw gusuplugincontracts)
target_compile_definitions(gusu_rust_lsp_outline_test PRIVATE
    GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}")
add_dependencies(gusu_rust_lsp_outline_test gsrusteditor gsgenericeditor gseditorservice gsrustanalyzer)
set_tests_properties(gusu_rust_lsp_outline_test PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
gusu_add_test(gusu_lsp_outline_model_test gusu_lsp_outline_model_test.cpp)
gusu_add_test(gusu_rust_std_outline_test gusu_rust_std_outline_test.cpp)
    target_link_libraries(gusu_rust_std_outline_test PRIVATE QCW::qcw gusuplugincontracts)
    target_compile_definitions(gusu_rust_std_outline_test PRIVATE
        GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}")
    add_dependencies(gusu_rust_std_outline_test gsrusteditor gsgenericeditor gseditorservice)
    set_tests_properties(gusu_rust_std_outline_test PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
    gusu_add_test(gusu_rust_window_test gusu_rust_window_test.cpp TestProjectCreator.h FakeBuildSystem.h)
    target_compile_definitions(gusu_rust_window_test PRIVATE
        GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}"
        GUSU_TRANSLATIONS_DIR="${CMAKE_SOURCE_DIR}/translations")
    target_link_libraries(gusu_rust_window_test PRIVATE QCW::qcw gusuplugincontracts)
    add_dependencies(gusu_rust_window_test
        gsgenericeditor gseditorservice gsrusteditor gsoutline gsproblemsview gssearchresultsview
        gsvcschangesview gsvcshistoryview gsbuildconsole gsrunconsole gsexecutablesview
        gsbuildservice gsrustperspective gsrustprojectview gsrustwindow
        gstypehierarchyview)

    # The Rust product must reach its event loop with writable configuration/data roots.
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/test-config/gusu_rust_app/data"
                        "${CMAKE_BINARY_DIR}/test-config/gusu_rust_app/config"
                        "${CMAKE_BINARY_DIR}/test-config/gusu_rust_app/cache")
    add_test(NAME gusu_rust_app_help COMMAND $<TARGET_FILE:gusu_rust> --help)
    set_tests_properties(gusu_rust_app_help PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;XDG_DATA_HOME=${CMAKE_BINARY_DIR}/test-config/gusu_rust_app/data;XDG_CONFIG_HOME=${CMAKE_BINARY_DIR}/test-config/gusu_rust_app/config;XDG_CACHE_HOME=${CMAKE_BINARY_DIR}/test-config/gusu_rust_app/cache;APPDATA=${CMAKE_BINARY_DIR}/test-config/gusu_rust_app/appdata;LOCALAPPDATA=${CMAKE_BINARY_DIR}/test-config/gusu_rust_app/localappdata"
        TIMEOUT 30
        LABELS "app"
    )
    if(UNIX)
        # The probe is stopped by timeout, so it leaves the workspace lock behind. Start from a
        # clean workspace: a reused PID would otherwise make QLockFile report "workspace in use".
        add_test(NAME gusu_rust_app_startup
            COMMAND ${CMAKE_COMMAND}
                -DAPP=$<TARGET_FILE:gusu_rust>
                -DWORKSPACE=rust-smoke-startup
                -DWORKSPACE_DIR=${CMAKE_BINARY_DIR}/test-config/gusu_rust_app/config/gusu/gusu_rust/rust-smoke-startup
                -P ${CMAKE_SOURCE_DIR}/tests/app_startup.cmake
        )
        set_tests_properties(gusu_rust_app_startup PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen;XDG_DATA_HOME=${CMAKE_BINARY_DIR}/test-config/gusu_rust_app/data;XDG_CONFIG_HOME=${CMAKE_BINARY_DIR}/test-config/gusu_rust_app/config;XDG_CACHE_HOME=${CMAKE_BINARY_DIR}/test-config/gusu_rust_app/cache;APPDATA=${CMAKE_BINARY_DIR}/test-config/gusu_rust_app/appdata;LOCALAPPDATA=${CMAKE_BINARY_DIR}/test-config/gusu_rust_app/localappdata"
            TIMEOUT 30
            LABELS "app"
        )
    endif()
    # The Python product must reach its event loop with writable configuration/data roots.
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/test-config/gusu_python_app/data"
                        "${CMAKE_BINARY_DIR}/test-config/gusu_python_app/config"
                        "${CMAKE_BINARY_DIR}/test-config/gusu_python_app/cache")
    add_test(NAME gusu_python_app_help COMMAND $<TARGET_FILE:gusu_python> --help)
    set_tests_properties(gusu_python_app_help PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;XDG_DATA_HOME=${CMAKE_BINARY_DIR}/test-config/gusu_python_app/data;XDG_CONFIG_HOME=${CMAKE_BINARY_DIR}/test-config/gusu_python_app/config;XDG_CACHE_HOME=${CMAKE_BINARY_DIR}/test-config/gusu_python_app/cache;APPDATA=${CMAKE_BINARY_DIR}/test-config/gusu_python_app/appdata;LOCALAPPDATA=${CMAKE_BINARY_DIR}/test-config/gusu_python_app/localappdata"
        TIMEOUT 30
        LABELS "app"
    )
    if(UNIX)
        add_test(NAME gusu_python_app_startup
            COMMAND ${CMAKE_COMMAND}
                -DAPP=$<TARGET_FILE:gusu_python>
                -DWORKSPACE=python-smoke-startup
                -DWORKSPACE_DIR=${CMAKE_BINARY_DIR}/test-config/gusu_python_app/config/gusu/gusu_python/python-smoke-startup
                -P ${CMAKE_SOURCE_DIR}/tests/app_startup.cmake
        )
        set_tests_properties(gusu_python_app_startup PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen;XDG_DATA_HOME=${CMAKE_BINARY_DIR}/test-config/gusu_python_app/data;XDG_CONFIG_HOME=${CMAKE_BINARY_DIR}/test-config/gusu_python_app/config;XDG_CACHE_HOME=${CMAKE_BINARY_DIR}/test-config/gusu_python_app/cache;APPDATA=${CMAKE_BINARY_DIR}/test-config/gusu_python_app/appdata;LOCALAPPDATA=${CMAKE_BINARY_DIR}/test-config/gusu_python_app/localappdata"
            TIMEOUT 30
            LABELS "app"
        )
    endif()
    set_tests_properties(gusu_rust_analyzer_integration_test PROPERTIES
        SKIP_RETURN_CODE 77 TIMEOUT 240)
    gusu_add_test(gusu_toml_editor_plugin_test gusu_toml_editor_plugin_test.cpp)
    target_link_libraries(gusu_toml_editor_plugin_test PRIVATE QCW::qcw gusuplugincontracts)
    target_compile_definitions(gusu_toml_editor_plugin_test PRIVATE
        GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}")
    add_dependencies(gusu_toml_editor_plugin_test gstomleditor gsgenericeditor gseditorservice)
    gusu_add_test(gusu_json_editor_plugin_test gusu_json_editor_plugin_test.cpp)
    target_link_libraries(gusu_json_editor_plugin_test PRIVATE QCW::qcw gusuplugincontracts)
    target_compile_definitions(gusu_json_editor_plugin_test PRIVATE
        GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}")
    add_dependencies(gusu_json_editor_plugin_test gsjsoneditor gsgenericeditor gseditorservice)
    gusu_add_test(gusu_sql_editor_plugin_test gusu_sql_editor_plugin_test.cpp)
    target_link_libraries(gusu_sql_editor_plugin_test PRIVATE QCW::qcw gusuplugincontracts)
    target_compile_definitions(gusu_sql_editor_plugin_test PRIVATE
        GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}")
    add_dependencies(gusu_sql_editor_plugin_test gssqllanguage gsqleditor gsgenericeditor gseditorservice)
    gusu_add_test(gusu_yaml_editor_plugin_test gusu_yaml_editor_plugin_test.cpp)
    target_link_libraries(gusu_yaml_editor_plugin_test PRIVATE QCW::qcw gusuplugincontracts)
    target_compile_definitions(gusu_yaml_editor_plugin_test PRIVATE
        GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}")
    add_dependencies(gusu_yaml_editor_plugin_test gsyamleditor gsgenericeditor gseditorservice)
    gusu_add_test(gusu_xml_editor_plugin_test gusu_xml_editor_plugin_test.cpp)
    target_link_libraries(gusu_xml_editor_plugin_test PRIVATE QCW::qcw gusuplugincontracts)
    target_compile_definitions(gusu_xml_editor_plugin_test PRIVATE
        GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}")
    add_dependencies(gusu_xml_editor_plugin_test gsxmleditor gsgenericeditor gseditorservice)
    gusu_add_test(gusu_shell_editor_plugin_test gusu_shell_editor_plugin_test.cpp)
    target_link_libraries(gusu_shell_editor_plugin_test PRIVATE QCW::qcw gusuplugincontracts)
    target_compile_definitions(gusu_shell_editor_plugin_test PRIVATE
        GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}")
    add_dependencies(gusu_shell_editor_plugin_test gsshelleditor gsgenericeditor gseditorservice)
    gusu_add_test(gusu_css_editor_plugin_test gusu_css_editor_plugin_test.cpp)
    target_link_libraries(gusu_css_editor_plugin_test PRIVATE QCW::qcw gusuplugincontracts)
    target_compile_definitions(gusu_css_editor_plugin_test PRIVATE
        GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}")
    add_dependencies(gusu_css_editor_plugin_test gscsseditor gsgenericeditor gseditorservice)
    gusu_add_test(gusu_html_editor_plugin_test gusu_html_editor_plugin_test.cpp)
    target_link_libraries(gusu_html_editor_plugin_test PRIVATE QCW::qcw gusuplugincontracts gusuhtmlview)
    target_compile_definitions(gusu_html_editor_plugin_test PRIVATE
        GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}")
    add_dependencies(gusu_html_editor_plugin_test gshtmleditor gsgenericeditor gseditorservice)
    gusu_add_test(gusu_markdown_editor_plugin_test gusu_markdown_editor_plugin_test.cpp)
    gusu_add_test(gusu_html_view_test gusu_html_view_test.cpp
        ${CMAKE_SOURCE_DIR}/plugins/languages/markdown/SuMarkdownRenderer.cpp)
    target_include_directories(gusu_html_view_test PRIVATE
        ${CMAKE_SOURCE_DIR}/plugins/languages/markdown)
    target_link_libraries(gusu_html_view_test PRIVATE gusuhtmlview md4c)
    gusu_add_test(gusu_markdown_renderer_test gusu_markdown_renderer_test.cpp
        ${CMAKE_SOURCE_DIR}/plugins/languages/markdown/SuMarkdownRenderer.cpp)
    target_include_directories(gusu_markdown_renderer_test PRIVATE
        ${CMAKE_SOURCE_DIR}/plugins/languages/markdown)
    target_link_libraries(gusu_markdown_renderer_test PRIVATE md4c)
    target_link_libraries(gusu_markdown_editor_plugin_test PRIVATE QCW::qcw gusuplugincontracts gusuhtmlview)
    target_compile_definitions(gusu_markdown_editor_plugin_test PRIVATE
        GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}")
    add_dependencies(gusu_markdown_editor_plugin_test gsmarkdowneditor gsgenericeditor gseditorservice)
    gusu_add_test(gusu_image_editor_plugin_test gusu_image_editor_plugin_test.cpp)
    target_link_libraries(gusu_image_editor_plugin_test PRIVATE QCW::qcw gusuplugincontracts)
    target_compile_definitions(gusu_image_editor_plugin_test PRIVATE
        GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}")
    add_dependencies(gusu_image_editor_plugin_test gsimageeditor gsgenericeditor gseditorservice)
    gusu_add_test(gusu_make_highlighter_test gusu_make_highlighter_test.cpp)
    target_link_libraries(gusu_make_highlighter_test PRIVATE treesittermake)
    target_compile_definitions(gusu_make_highlighter_test PRIVATE
        GUSU_MAKE_HIGHLIGHTS="${CMAKE_SOURCE_DIR}/plugins/languages/make/treesitter/make/highlights.scm"
        GUSU_MAKE_FOLDS="${CMAKE_SOURCE_DIR}/plugins/languages/make/treesitter/make/folds.scm"
    )
    gusu_add_test(gusu_meson_sync_test gusu_meson_sync_test.cpp
        ${CMAKE_SOURCE_DIR}/plugins/languages/meson/SuMesonFileModel.cpp)
    target_include_directories(gusu_meson_sync_test PRIVATE ${CMAKE_SOURCE_DIR}/plugins/languages/meson)

    gusu_add_test(gusu_meson_highlighter_test gusu_meson_highlighter_test.cpp)
    target_link_libraries(gusu_meson_highlighter_test PRIVATE treesittermeson)
    target_compile_definitions(gusu_meson_highlighter_test PRIVATE
        GUSU_MESON_HIGHLIGHTS="${CMAKE_SOURCE_DIR}/plugins/languages/meson/treesitter/meson/highlights.scm"
        GUSU_MESON_FOLDS="${CMAKE_SOURCE_DIR}/plugins/languages/meson/treesitter/meson/folds.scm"
    )
    gusu_add_test(gusu_cpp_tree_sitter_highlighter_test gusu_cpp_tree_sitter_highlighter_test.cpp
        ${CMAKE_SOURCE_DIR}/plugins/languages/cpp/cppeditor/SuCppTreeSitter.cpp
        ${CMAKE_SOURCE_DIR}/plugins/languages/cpp/cppeditor/SuCppHighlighter.cpp
        ${CMAKE_SOURCE_DIR}/plugins/languages/cpp/cppeditor/SuCppTreeSitterHighlighter.cpp)
    target_include_directories(gusu_cpp_tree_sitter_highlighter_test PRIVATE
        ${CMAKE_SOURCE_DIR}/plugins/languages/cpp/cppeditor)
    target_link_libraries(gusu_cpp_tree_sitter_highlighter_test PRIVATE treesittercpp)
    set_target_properties(gusu_cpp_tree_sitter_highlighter_test PROPERTIES AUTOMOC ON)
    target_compile_definitions(gusu_cpp_tree_sitter_highlighter_test PRIVATE
        GUSU_CPP_HIGHLIGHTS="${CMAKE_SOURCE_DIR}/plugins/languages/cpp/cppeditor/treesitter/cpp/highlights.scm")
    gusu_add_test(gusu_debug_launch_dialog_test gusu_debug_launch_dialog_test.cpp)
target_include_directories(gusu_debug_launch_dialog_test PRIVATE
    ${CMAKE_SOURCE_DIR}/core/run)
gusu_add_test(gusu_debug_execution_line_test gusu_debug_execution_line_test.cpp)
gusu_add_test(gusu_debug_perspective_test gusu_debug_perspective_test.cpp)
target_compile_definitions(gusu_debug_perspective_test PRIVATE
    GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}"
)
target_link_libraries(gusu_debug_perspective_test PRIVATE gusuplugincontracts)
add_dependencies(gusu_debug_perspective_test
    gsdebugview gsvariablesview gsregistersview gsbreakpointsview gsdebugconsole
    gsrunconsole gsexecutablesview gsproblemsview gssearchresultsview gsbuildconsole
    gsvcschangesview gscppprojectview gscppperspective gscppdebugperspective
    gsoutline gstypehierarchyview
)
gusu_add_test(gusu_rust_debug_perspective_test gusu_rust_debug_perspective_test.cpp)
target_compile_definitions(gusu_rust_debug_perspective_test PRIVATE
    GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}"
)
target_link_libraries(gusu_rust_debug_perspective_test PRIVATE gusuplugincontracts)
add_dependencies(gusu_rust_debug_perspective_test
    gsdebugview gsvariablesview gsregistersview gsbreakpointsview gsdebugconsole
    gsrunconsole gsexecutablesview gsproblemsview gssearchresultsview gsbuildconsole
    gsvcschangesview gsrustprojectview gsrustperspective gsrustdebugperspective
    gsoutline gstypehierarchyview
)
gusu_add_test(gusu_debug_view_test gusu_debug_view_test.cpp TestProjectCreator.h)
target_compile_definitions(gusu_debug_view_test PRIVATE
    GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}"
    GUSU_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)
# The model classes live in the view plugins now; the test includes SuDebugModel.h for its
# public role enum but does not link the plugin, so it gets the header directory only.
target_include_directories(gusu_debug_view_test PRIVATE
    ${CMAKE_SOURCE_DIR}/plugins/debug/debugview
)
target_link_libraries(gusu_debug_view_test PRIVATE gusuplugincontracts)
add_dependencies(gusu_debug_view_test gsdebugservice gsdebugview gsvariablesview gsregistersview
    gsbreakpointsview gsdebugconsole)
gusu_add_test(gusu_debug_plugin_test gusu_debug_plugin_test.cpp)
target_compile_definitions(gusu_debug_plugin_test PRIVATE
    GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}"
    GUSU_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)
target_link_libraries(gusu_debug_plugin_test PRIVATE gusuplugincontracts)
add_dependencies(gusu_debug_plugin_test gsdebugservice)
gusu_add_test(gusu_diffview_plugin_test gusu_diffview_plugin_test.cpp)
target_compile_definitions(gusu_diffview_plugin_test PRIVATE
    GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}"
)
target_link_libraries(gusu_diffview_plugin_test PRIVATE gusuplugincontracts)
add_dependencies(gusu_diffview_plugin_test gsdiffview gscppeditor)
    gusu_add_test(gusu_cpp_editor_plugin_test gusu_cpp_editor_plugin_test.cpp)
    target_compile_definitions(gusu_cpp_editor_plugin_test PRIVATE
        GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}"
        GUSU_TRANSLATIONS_DIR="${CMAKE_SOURCE_DIR}/translations"
    )
    target_link_libraries(gusu_cpp_editor_plugin_test PRIVATE gusuplugincontracts)
    add_dependencies(gusu_cpp_editor_plugin_test gscppeditor gscppsupport gsgenericeditor gscppclangd gseditorservice)
    gusu_add_test(gusu_cmake_editor_plugin_test gusu_cmake_editor_plugin_test.cpp)
    target_compile_definitions(gusu_cmake_editor_plugin_test PRIVATE
        GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}"
    )
    target_link_libraries(gusu_cmake_editor_plugin_test PRIVATE gusuplugincontracts)
    add_dependencies(gusu_cmake_editor_plugin_test gscmakeeditor gsgenericeditor gseditorservice)

    gusu_add_test(gusu_problems_navigation_test gusu_problems_navigation_test.cpp)
    target_compile_definitions(gusu_problems_navigation_test PRIVATE
        GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}"
    )
    add_dependencies(gusu_problems_navigation_test gsproblemsview gsgenericeditor)
    gusu_add_test(gusu_clangd_integration_test gusu_clangd_integration_test.cpp)
    target_compile_definitions(gusu_clangd_integration_test PRIVATE
        GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}"
    )
    add_dependencies(gusu_clangd_integration_test gscppclangd)
    set_tests_properties(gusu_clangd_integration_test PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 90)

    gusu_add_test(gusu_cpp_project_plugins_test gusu_cpp_project_plugins_test.cpp)
    target_compile_definitions(gusu_cpp_project_plugins_test PRIVATE
        GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}"
    )
    add_dependencies(gusu_cpp_project_plugins_test
        gscppcmakeproject gscppmakeproject gscppmesonproject
        gscppcmakebuild gscppmesonbuild gscppmakebuild gscppsupport
    )

    add_dependencies(gusu_rust_project_plugins_test
        gsrustproject gscargobuild gsrusttoolchain gscppcmakebuild gscpptoolchain
    )

    gusu_add_test(gusu_vcs_absence_test gusu_vcs_absence_test.cpp TestProjectCreator.h)
    target_compile_definitions(gusu_vcs_absence_test PRIVATE
        GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}"
    )
    target_link_libraries(gusu_vcs_absence_test PRIVATE gusuplugincontracts)
    add_dependencies(gusu_vcs_absence_test
        gsvcschangesview gsvcshistoryview gseditorservice gsgenericeditor gscppeditor gscppprojectview gsoutline
        gsproblemsview gsbuildconsole gsexecutablesview gsrunconsole gscppperspective gscppwindow
    )
    set_tests_properties(gusu_vcs_absence_test PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)

    gusu_add_test(gusu_vcs_plugin_test gusu_vcs_plugin_test.cpp TestProjectCreator.h)
    target_compile_definitions(gusu_vcs_plugin_test PRIVATE
        GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}"
        GUSU_TRANSLATIONS_DIR="${CMAKE_SOURCE_DIR}/translations"
    )
    target_link_libraries(gusu_vcs_plugin_test PRIVATE gusuplugincontracts)
    add_dependencies(gusu_vcs_plugin_test
        gsvcsservice gsvcsconsole gsvcschangesview gsvcsdiffview gsvcshistoryview gseditorservice gsgenericeditor
        gscppeditor
        gscppprojectview gsoutline
        gsproblemsview gsbuildconsole gsexecutablesview gsrunconsole gscppperspective gscppwindow
    )
    set_tests_properties(gusu_vcs_plugin_test PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)

    gusu_add_test(gusu_vcs_e2e_test gusu_vcs_e2e_test.cpp TestProjectCreator.h
        ${CMAKE_SOURCE_DIR}/plugins/ide/cpp/projectview/SuVcsProjectDecoration.cpp)
    target_include_directories(gusu_vcs_e2e_test PRIVATE
        ${CMAKE_SOURCE_DIR}/plugins/ide/cpp/projectview)
    target_compile_definitions(gusu_vcs_e2e_test PRIVATE
        GUSU_PLUGIN_DIR="${GUSU_COMMON_PLUGIN_DIR}"
    )
    target_link_libraries(gusu_vcs_e2e_test PRIVATE gusuplugincontracts)
    set_target_properties(gusu_vcs_e2e_test PROPERTIES AUTOMOC ON)
    add_dependencies(gusu_vcs_e2e_test gsvcsservice gsvcschangesview gseditorservice gsgenericeditor)
    set_tests_properties(gusu_vcs_e2e_test PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 180)

# Application-level smoke: command-line handling must work without opening a window.
add_test(NAME gusu_app_help COMMAND $<TARGET_FILE:gusu_cpp> --help)
set_tests_properties(gusu_app_help PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;XDG_CONFIG_HOME=${CMAKE_BINARY_DIR}/test-config/gusu_app_help;APPDATA=${CMAKE_BINARY_DIR}/test-config/gusu_app_help/appdata;LOCALAPPDATA=${CMAKE_BINARY_DIR}/test-config/gusu_app_help/localappdata"
    TIMEOUT 30
    LABELS "app"
)

# The real application must reach its event loop with a writable configuration root. If it
# exits before the timeout, startup failed; the timeout kill is the expected outcome.
if(UNIX)
add_test(NAME gusu_app_startup
    COMMAND ${CMAKE_COMMAND}
        -DAPP=$<TARGET_FILE:gusu_cpp>
        -DWORKSPACE=smoke-startup
        -DWORKSPACE_DIR=${CMAKE_BINARY_DIR}/test-config/gusu_app_startup/gusu/gusu_cpp/smoke-startup
        -P ${CMAKE_SOURCE_DIR}/tests/app_startup.cmake
)
set_tests_properties(gusu_app_startup PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;XDG_CONFIG_HOME=${CMAKE_BINARY_DIR}/test-config/gusu_app_startup;APPDATA=${CMAKE_BINARY_DIR}/test-config/gusu_app_startup/appdata;LOCALAPPDATA=${CMAKE_BINARY_DIR}/test-config/gusu_app_startup/localappdata"
    TIMEOUT 30
    LABELS "app"
)
endif()

if(GUSU_TEST_ENVIRONMENT_MODIFICATIONS)
    get_property(gusu_test_names DIRECTORY PROPERTY TESTS)
    if(gusu_test_names)
        set_tests_properties(${gusu_test_names} PROPERTIES
            ENVIRONMENT_MODIFICATION "${GUSU_TEST_ENVIRONMENT_MODIFICATIONS}")
    endif()
endif()
