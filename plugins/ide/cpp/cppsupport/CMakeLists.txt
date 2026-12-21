set(TARGET gscppsupport)

qt_add_plugin(${TARGET}
    PluginInfo.h
    gscppsupport.json
    SuCppSupport.h SuCppSupport.cpp
    SuCppTemplatesPreferencesPage.h SuCppTemplatesPreferencesPage.cpp
    SuCppOutlinePreferencesPage.h SuCppOutlinePreferencesPage.cpp
    SuCppFileHeaderPreferencesPage.h SuCppFileHeaderPreferencesPage.cpp
    SuCppFileNamingPreferencesPage.h SuCppFileNamingPreferencesPage.cpp
)

set_target_properties(${TARGET} PROPERTIES
    POSITION_INDEPENDENT_CODE ON
)
gusu_deploy_plugin(${TARGET} "lib/gusu/plugins/gusucommon")
target_link_libraries(${TARGET} PRIVATE
    QCW::qcw
    QCWDOCK::qcwdocking
    gusucore
    gscppcommon
    gusuplugincontracts
    Qt6::Widgets
)

target_include_directories(${TARGET} PRIVATE
    ../common
)
