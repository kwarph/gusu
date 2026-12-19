set(TARGET gscppclangd)

qt_add_plugin(${TARGET}
    PluginInfo.h
    gscppclangd.json
    SuClangdProblemsConnector.h SuClangdProblemsConnector.cpp
    SuClangdRootDiscovery.h SuClangdRootDiscovery.cpp
    SuClangdService.h SuClangdService.cpp
    SuClangdServiceProvider.h SuClangdServiceProvider.cpp
    SuClangdSettings.h SuClangdSettings.cpp
    SuClangdPreferencesPage.h SuClangdPreferencesPage.cpp
)

set_target_properties(${TARGET} PROPERTIES
    POSITION_INDEPENDENT_CODE ON
)
gusu_mark_language_plugin(${TARGET} cpp)

target_link_libraries(${TARGET} PRIVATE
    QCW::qcw
    QCWDOCK::qcwdocking
    gusucore
    gusuplugincontracts
    Qt6::Widgets
)

add_custom_command(TARGET ${TARGET} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/bin/plugins"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "$<TARGET_FILE:${TARGET}>" "${CMAKE_BINARY_DIR}/bin/plugins/"
    COMMENT "Deploying ${TARGET} to bin/plugins"
)
