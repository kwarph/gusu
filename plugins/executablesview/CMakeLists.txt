set(TARGET gsexecutablesview)

qt_add_plugin(${TARGET}
    PluginInfo.h
    gsexecutablesview.json
    SuExecutablesModel.h SuExecutablesModel.cpp
    SuExecutablesProxyModel.h SuExecutablesProxyModel.cpp
    SuExecutablesView.h SuExecutablesView.cpp
    SuRunConfigurationDialog.h SuRunConfigurationDialog.cpp
    SuExecutablesViewCreator.h SuExecutablesViewCreator.cpp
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
