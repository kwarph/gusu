set(TARGET gsbuildservice)

qt_add_plugin(${TARGET}
    PluginInfo.h
    SuBuildServiceImpl.cpp
    SuBuildServiceImpl.h
    SuBuildServiceProvider.cpp
    SuBuildServiceProvider.h
    gsbuildservice.json
)

set_target_properties(${TARGET} PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_link_libraries(${TARGET} PRIVATE
    QCW::qcw
    gusucore
    gusuplugincontracts
    Qt6::Widgets
    Qt6::Concurrent
)

gusu_deploy_plugin(${TARGET} "lib/gusu/plugins/gusucommon")
