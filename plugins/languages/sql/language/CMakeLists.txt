set(TARGET gssqllanguage)

qt_add_plugin(${TARGET}
    PluginInfo.h
    gssqllanguage.json
    SuSqlLanguageService.h SuSqlLanguageService.cpp
    SuSqlServiceProvider.h SuSqlServiceProvider.cpp
)

set_target_properties(${TARGET} PROPERTIES
    POSITION_INDEPENDENT_CODE ON
)
gusu_deploy_plugin(${TARGET} "lib/gusu/plugins/gusucommon")
target_link_libraries(${TARGET} PRIVATE
    QCW::qcw
    QCWDOCK::qcwdocking
    gusucore
    gusuplugincontracts
    treesitterruntime
    treesitterSql
    Qt6::Widgets
)
