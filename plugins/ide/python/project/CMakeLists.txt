set(TARGET gspythonproject)

qt_add_plugin(${TARGET}
    PluginInfo.h
    gspythonproject.json
    SuPythonProjectCreator.h SuPythonProjectCreator.cpp
    SuPythonProjectCreatingPanel.h SuPythonProjectCreatingPanel.cpp
)

set_target_properties(${TARGET} PROPERTIES POSITION_INDEPENDENT_CODE ON)
gusu_deploy_plugin(${TARGET} "lib/gusu/plugins/gusupython")
target_link_libraries(${TARGET} PRIVATE
    QCW::qcw
    gusucore
    gusuPythonCommon
    Qt6::Widgets
)
