set(TARGET gscpptoolchain)

qt_add_plugin(${TARGET}
    PluginInfo.h
    gscpptoolchain.json
    SuCompilerPreferencesPage.h SuCompilerPreferencesPage.cpp
    SuCppToolchainProvider.h SuCppToolchainProvider.cpp
)

set_target_properties(${TARGET} PROPERTIES
    POSITION_INDEPENDENT_CODE ON
)
gusu_deploy_plugin(${TARGET} "lib/gusu/plugins/gusucpp")
target_link_libraries(${TARGET} PRIVATE
    QCW::qcw
    gusucore
    Qt6::Widgets
)
