set(TARGET gseditorservice)

qt_add_plugin(${TARGET}
    PluginInfo.h
    SuEditorServiceProvider.h SuEditorServiceProvider.cpp
    SuEditorPreferencesPage.h SuEditorPreferencesPage.cpp
    SuProjectEncodingPreferencesPage.h SuProjectEncodingPreferencesPage.cpp
    SuEditorAppearancePreferencesPage.h SuEditorAppearancePreferencesPage.cpp
    SuVcsEditorDecoration.h SuVcsEditorDecoration.cpp
    gseditorservice.json
)

set_target_properties(${TARGET} PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_link_libraries(${TARGET} PRIVATE
    QCW::qcw
    gusucore
    gusuplugincontracts
    Qt6::Widgets
)

gusu_deploy_plugin(${TARGET} "lib/gusu/plugins/gusucommon")
