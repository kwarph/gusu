set(TARGET gspythontoolchain)

qt_add_plugin(${TARGET}
    PluginInfo.h
    gspythontoolchain.json
    SuPythonToolchainPreferencesPage.h SuPythonToolchainPreferencesPage.cpp
    SuPythonToolchainProvider.h SuPythonToolchainProvider.cpp
)

set_target_properties(${TARGET} PROPERTIES POSITION_INDEPENDENT_CODE ON)
gusu_deploy_plugin(${TARGET} "lib/gusu/plugins/gusupython")
target_link_libraries(${TARGET} PRIVATE
    QCW::qcw
    gusucore
    gusuplugincontracts
    gusuPythonCommon
    Qt6::Widgets
)
