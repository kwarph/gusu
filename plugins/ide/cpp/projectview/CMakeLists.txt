set(TARGET gscppprojectview)

qt_add_plugin(${TARGET}
    PluginInfo.h
    gscppprojectview.json
    SuCppProjectView.h SuCppProjectView.cpp
    SuCppProjectViewCreator.h SuCppProjectViewCreator.cpp
    SuVcsProjectDecoration.h SuVcsProjectDecoration.cpp
)

set_target_properties(${TARGET} PROPERTIES
    POSITION_INDEPENDENT_CODE ON
)
gusu_deploy_plugin(${TARGET} "lib/gusu/plugins/gusucpp")
target_link_libraries(${TARGET} PRIVATE
    QCW::qcw
    QCWDOCK::qcwdocking
    gusucore
    gusuplugincontracts
    Qt6::Widgets
)
