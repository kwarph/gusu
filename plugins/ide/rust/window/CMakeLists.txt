set(TARGET gsrustwindow)

qt_add_plugin(${TARGET}
    PluginInfo.h
    gsrustwindow.json
    SuRustWindow.h SuRustWindow.cpp
    SuRustWindowCreator.h SuRustWindowCreator.cpp
)

set_target_properties(${TARGET} PROPERTIES
    POSITION_INDEPENDENT_CODE ON
)
gusu_deploy_plugin(${TARGET} "lib/gusu/plugins/gusurust")
target_link_libraries(${TARGET} PRIVATE
    QCW::qcw
    QCWDOCK::qcwdocking
    gusucore
    gusuplugincontracts
    gusuidewindow
    Qt6::Widgets
)
