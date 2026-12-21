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
gusu_deploy_plugin(${TARGET} "lib/gusu/plugins/gusucommon")
target_link_libraries(${TARGET} PRIVATE
    QCW::qcw
    QCWDOCK::qcwdocking
    gusucore
    gusuplugincontracts
    Qt6::Widgets
)
