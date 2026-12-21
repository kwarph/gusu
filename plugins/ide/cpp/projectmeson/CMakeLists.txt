set(TARGET gscppmesonproject)

qt_add_plugin(${TARGET}
    PluginInfo.h
    gscppmesonproject.json
    SuCppMesonProjectCreator.h SuCppMesonProjectCreator.cpp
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
    gscppcommon
    Qt6::Widgets
)

target_include_directories(${TARGET} PRIVATE
    ../common
)
