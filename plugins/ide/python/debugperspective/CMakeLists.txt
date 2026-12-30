set(TARGET gspythondebugperspective)

qt_add_plugin(${TARGET}
    PluginInfo.h
    gspythondebugperspective.json
    SuPythonDebugPerspective.h SuPythonDebugPerspective.cpp
    SuPythonDebugPerspectiveCreator.h SuPythonDebugPerspectiveCreator.cpp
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
