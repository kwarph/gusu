set(TARGET gsgenericeditor)

qt_add_plugin(${TARGET}
    PluginInfo.h
    gsgenericeditor.json
    SuGenericEditorCreator.h SuGenericEditorCreator.cpp
)

set_target_properties(${TARGET} PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_link_libraries(${TARGET} PRIVATE
    QCW::qcw
    gusucore
    gusuplugincontracts
    Qt6::Widgets
)

gusu_deploy_plugin(${TARGET} "lib/gusu/plugins/gusucommon")
