set(TARGET gspythonrun)

qt_add_plugin(${TARGET}
    PluginInfo.h
    gspythonrun.json
    SuPythonRunConfigurationDialog.h SuPythonRunConfigurationDialog.cpp
    SuPythonRunConfigurationsView.h SuPythonRunConfigurationsView.cpp
    SuPythonRunConfigurationsViewCreator.h SuPythonRunConfigurationsViewCreator.cpp
)

set_target_properties(${TARGET} PROPERTIES POSITION_INDEPENDENT_CODE ON)
gusu_deploy_plugin(${TARGET} "lib/gusu/plugins/gusupython")
target_link_libraries(${TARGET} PRIVATE
    QCW::qcw
    QCWDOCK::qcwdocking
    gusucore
    gusuplugincontracts
    gusuPythonCommon
    Qt6::Widgets
)
