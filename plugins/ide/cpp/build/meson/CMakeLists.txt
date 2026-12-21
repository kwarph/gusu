set(TARGET gscppmesonbuild)

qt_add_plugin(${TARGET}
    PluginInfo.h
    gscppmesonbuildsystem.json
    SuCppMesonBuildSystem.h SuCppMesonBuildSystem.cpp
    SuMesonIntrospect.h SuMesonIntrospect.cpp
    SuMesonOutputParser.h SuMesonOutputParser.cpp
)

set_target_properties(${TARGET} PROPERTIES POSITION_INDEPENDENT_CODE ON)
gusu_deploy_plugin(${TARGET} "lib/gusu/plugins/gusucpp")
target_link_libraries(${TARGET} PRIVATE
    QCW::qcw
    gusucore
    Qt6::Core
)
