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
gusu_mark_language_plugin(${TARGET} markdown)

target_link_libraries(${TARGET} PRIVATE
    QCW::qcw
    QCWDOCK::qcwdocking
    gusucore
    gusuplugincontracts
    gusuhtmlview
    md4c
    Qt6::Widgets
)

add_custom_command(TARGET ${TARGET} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/bin/plugins"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "$<TARGET_FILE:${TARGET}>" "${CMAKE_BINARY_DIR}/bin/plugins/"
    COMMENT "Deploying ${TARGET} to bin/plugins"
)
