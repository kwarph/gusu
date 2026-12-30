set(TARGET gspythonwindow)

qt_add_plugin(${TARGET}
    PluginInfo.h
    gspythonwindow.json
    SuPythonWindow.h SuPythonWindow.cpp
    SuPythonWindowCreator.h SuPythonWindowCreator.cpp
)

set_target_properties(${TARGET} PROPERTIES
    POSITION_INDEPENDENT_CODE ON
)
gusu_deploy_plugin(${TARGET} "lib/gusu/plugins/gusupython")
target_link_libraries(${TARGET} PRIVATE
    QCW::qcw
    QCWDOCK::qcwdocking
    gusucore
    gusuplugincontracts
    gusuPythonCommon
    gusuidewindow
    Qt6::Widgets
)
