set(TARGET gsmarkdowneditor)

qt_add_plugin(${TARGET}
    PluginInfo.h
    gsmarkdowneditor.json
    SuMarkdownEditor.h SuMarkdownEditor.cpp
    SuMarkdownEditorCreator.h SuMarkdownEditorCreator.cpp
    SuMarkdownHighlighter.h SuMarkdownHighlighter.cpp
    SuMarkdownOutlineModel.h SuMarkdownOutlineModel.cpp
    SuMarkdownOutlineProxyModel.h SuMarkdownOutlineProxyModel.cpp
    SuMarkdownPreviewFind.h SuMarkdownPreviewFind.cpp
    SuMarkdownRenderer.h SuMarkdownRenderer.cpp
    SuMarkdownPreviewStyle.h SuMarkdownPreviewStyle.cpp
    SuMarkdownImageViewer.h SuMarkdownImageViewer.cpp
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
    gusuhtmlview
    md4c
    Qt6::Widgets
)
