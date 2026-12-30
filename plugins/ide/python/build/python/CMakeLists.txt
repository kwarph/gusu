set(TARGET gspythonbuild)

qt_add_plugin(${TARGET}
    PluginInfo.h
    gspythonbuild.json
    SuPythonBuildSystem.h SuPythonBuildSystem.cpp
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
