set(TARGET gsrustproject)

qt_add_plugin(${TARGET}
    PluginInfo.h
    gsrustproject.json
    SuRustProjectCreator.h SuRustProjectCreator.cpp
    SuRustProjectCreatingPanel.h SuRustProjectCreatingPanel.cpp
)

set_target_properties(${TARGET} PROPERTIES POSITION_INDEPENDENT_CODE ON)
gusu_deploy_plugin(${TARGET} "lib/gusu/plugins/gusucommon")
target_link_libraries(${TARGET} PRIVATE
    QCW::qcw
    gusucore
    Qt6::Widgets
)
