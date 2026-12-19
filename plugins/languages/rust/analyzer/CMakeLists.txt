set(TARGET gsrustanalyzer)

qt_add_plugin(${TARGET}
    PluginInfo.h
    gsrustanalyzer.json
    SuRustAnalyzerPreferencesPage.h SuRustAnalyzerPreferencesPage.cpp
    SuRustAnalyzerProblemsConnector.h SuRustAnalyzerProblemsConnector.cpp
    SuRustAnalyzerRootDiscovery.h SuRustAnalyzerRootDiscovery.cpp
    SuRustAnalyzerService.h SuRustAnalyzerService.cpp
    SuRustAnalyzerServiceProvider.h SuRustAnalyzerServiceProvider.cpp
    SuRustAnalyzerSettings.h SuRustAnalyzerSettings.cpp
)

set_target_properties(${TARGET} PROPERTIES
    POSITION_INDEPENDENT_CODE ON
)
gusu_mark_language_plugin(${TARGET} rust)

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
