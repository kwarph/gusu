set(TARGET gshtmleditor)

qt_add_plugin(${TARGET}
    PluginInfo.h
    gshtmleditor.json
    SuHtmlEditor.h SuHtmlEditor.cpp
    SuHtmlPreviewFind.h SuHtmlPreviewFind.cpp
    SuHtmlEditorCreator.h SuHtmlEditorCreator.cpp
    SuHtmlTreeSitter.h SuHtmlTreeSitter.cpp
)

set_target_properties(${TARGET} PROPERTIES
    POSITION_INDEPENDENT_CODE ON
)
gusu_deploy_plugin(${TARGET} "lib/gusu/plugins/gusucommon")
qt_add_resources(${TARGET} "html_treesitter"
    PREFIX "/gusu"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}"
    FILES
        treesitter/html/highlights.scm
        treesitter/html/folds.scm
)

target_link_libraries(${TARGET} PRIVATE
    QCW::qcw
    QCWDOCK::qcwdocking
    gusucore
    gusuplugincontracts
    gusuhtmlview
    treesitterruntime
    treesitterhtml
    Qt6::Widgets
)
