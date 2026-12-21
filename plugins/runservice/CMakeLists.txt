set(TARGET gsrunservice)

qt_add_plugin(${TARGET}
    PluginInfo.h
    gsrunservice.json
    SuRunServiceProvider.h SuRunServiceProvider.cpp
    SuRunServiceImpl.h SuRunServiceImpl.cpp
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
