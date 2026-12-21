set(TARGET gsshelleditor)

qt_add_plugin(${TARGET}
    PluginInfo.h
    gsshelleditor.json
    SuShellEditor.h SuShellEditor.cpp
    SuShellEditorCreator.h SuShellEditorCreator.cpp
    SuShellTreeSitter.h SuShellTreeSitter.cpp
)

set_target_properties(${TARGET} PROPERTIES
    POSITION_INDEPENDENT_CODE ON
)
gusu_deploy_plugin(${TARGET} "lib/gusu/plugins/gusucommon")
qt_add_resources(${TARGET} "shell_treesitter"
    PREFIX "/gusu"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}"
    FILES
        treesitter/shell/highlights.scm
        treesitter/shell/folds.scm
)

target_link_libraries(${TARGET} PRIVATE
    QCW::qcw
    QCWDOCK::qcwdocking
    gusucore
    gusuplugincontracts
    treesitterruntime
    treesitterbash
    Qt6::Widgets
)
