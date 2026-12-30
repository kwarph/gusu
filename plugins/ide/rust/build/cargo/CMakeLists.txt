set(TARGET gscargobuild)

qt_add_plugin(${TARGET}
    PluginInfo.h
    gscargobuild.json
    SuCargoBuildSystem.h SuCargoBuildSystem.cpp
    SuCargoOutputParser.h SuCargoOutputParser.cpp
    SuCargoTestRegistry.h SuCargoTestRegistry.cpp
)

set_target_properties(${TARGET} PROPERTIES POSITION_INDEPENDENT_CODE ON)
gusu_deploy_plugin(${TARGET} "lib/gusu/plugins/gusurust")
target_link_libraries(${TARGET} PRIVATE
    QCW::qcw
    gusucore
    Qt6::Widgets
)
