set(TARGET gscppmakebuild)

qt_add_plugin(${TARGET}
    PluginInfo.h
    gscppmakebuildsystem.json
    SuCppMakeBuildSystem.h SuCppMakeBuildSystem.cpp
    SuMakefile.h SuMakefile.cpp
    SuMakeOutputParser.h SuMakeOutputParser.cpp
)

set_target_properties(${TARGET} PROPERTIES POSITION_INDEPENDENT_CODE ON)
gusu_deploy_plugin(${TARGET} "lib/gusu/plugins/gusucpp")
target_link_libraries(${TARGET} PRIVATE
    QCW::qcw
    gusucore
    Qt6::Core
)
