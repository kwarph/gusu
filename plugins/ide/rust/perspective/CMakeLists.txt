set(TARGET gsrustperspective)

qt_add_plugin(${TARGET}
    PluginInfo.h
    gsrustperspective.json
    SuRustPerspective.h SuRustPerspective.cpp
    SuRustPerspectiveCreator.h SuRustPerspectiveCreator.cpp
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
    Qt6::Widgets
)
