set(TARGET gsrunconsole)

qt_add_plugin(${TARGET}
    PluginInfo.h
    gsrunconsole.json
    SuRunConsole.h SuRunConsole.cpp
    SuRunConsoleHost.h SuRunConsoleHost.cpp
    SuRunConsoleHostCreator.h SuRunConsoleHostCreator.cpp
)

set_target_properties(${TARGET} PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_link_libraries(${TARGET} PRIVATE
    QCW::qcw
    QCWDOCK::qcwdocking
    gusucore
    gusuplugincontracts
    Qt6::Widgets
)

gusu_deploy_plugin(${TARGET} "lib/gusu/plugins/gusucommon")
