set(TARGET gspythonprojectview)

qt_add_plugin(${TARGET}
    PluginInfo.h
    gspythonprojectview.json
    SuPythonProjectView.h SuPythonProjectView.cpp
    SuPythonProjectViewCreator.h SuPythonProjectViewCreator.cpp
    SuVcsProjectDecoration.h SuVcsProjectDecoration.cpp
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
    Qt6::Widgets
)
