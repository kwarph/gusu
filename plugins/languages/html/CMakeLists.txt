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
gusu_mark_language_plugin(${TARGET} html)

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

add_custom_command(TARGET ${TARGET} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/bin/plugins"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "$<TARGET_FILE:${TARGET}>" "${CMAKE_BINARY_DIR}/bin/plugins/"
    COMMENT "Deploying ${TARGET} to bin/plugins"
)
