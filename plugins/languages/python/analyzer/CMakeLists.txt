set(TARGET gspythonanalyzer)

qt_add_plugin(${TARGET}
    PluginInfo.h
    gspythonanalyzer.json
    SuPythonAnalyzerPreferencesPage.h SuPythonAnalyzerPreferencesPage.cpp
    SuPythonAnalyzerProblemsConnector.h SuPythonAnalyzerProblemsConnector.cpp
    SuPythonRootDiscovery.h SuPythonRootDiscovery.cpp
    SuPythonAnalyzerService.h SuPythonAnalyzerService.cpp
    SuPythonAnalyzerServiceProvider.h SuPythonAnalyzerServiceProvider.cpp
)

set_target_properties(${TARGET} PROPERTIES
    POSITION_INDEPENDENT_CODE ON
)
gusu_deploy_plugin(${TARGET} "lib/gusu/plugins/gusucommon")
target_link_libraries(${TARGET} PRIVATE
    QCW::qcw
    gusucore
    gusuplugincontracts
    gusuPythonCommon
    Qt6::Widgets
)
