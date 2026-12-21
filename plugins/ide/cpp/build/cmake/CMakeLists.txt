set(TARGET gscppcmakebuild)

qt_add_plugin(${TARGET}
    PluginInfo.h
    gscppcmakebuildsystem.json
    SuCppCMakeBuildSystem.h SuCppCMakeBuildSystem.cpp
    SuCmakeFileApi.h SuCmakeFileApi.cpp
    SuCmakeTestRegistry.h SuCmakeTestRegistry.cpp
)

set_target_properties(${TARGET} PROPERTIES POSITION_INDEPENDENT_CODE ON)
gusu_deploy_plugin(${TARGET} "lib/gusu/plugins/gusucpp")
target_link_libraries(${TARGET} PRIVATE
    QCW::qcw
    gusucore
    Qt6::Core
)
