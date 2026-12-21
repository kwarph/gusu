set(TARGET gscsseditor)

qt_add_plugin(${TARGET}
    PluginInfo.h
    gscsseditor.json
    SuCssEditor.h SuCssEditor.cpp
    SuCssEditorCreator.h SuCssEditorCreator.cpp
    SuCssTreeSitter.h SuCssTreeSitter.cpp
)

set_target_properties(${TARGET} PROPERTIES
    POSITION_INDEPENDENT_CODE ON
)
gusu_deploy_plugin(${TARGET} "lib/gusu/plugins/gusucommon")
qt_add_resources(${TARGET} "css_treesitter"
    PREFIX "/gusu"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}"
    FILES
        treesitter/css/highlights.scm
        treesitter/css/folds.scm
)

target_link_libraries(${TARGET} PRIVATE
    QCW::qcw
    QCWDOCK::qcwdocking
    gusucore
    gusuplugincontracts
    treesitterruntime
    treesittercss
    Qt6::Widgets
)
