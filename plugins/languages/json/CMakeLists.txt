set(TARGET gsjsoneditor)

qt_add_plugin(${TARGET}
    PluginInfo.h
    gsjsoneditor.json
    SuJsonEditor.h SuJsonEditor.cpp
    SuJsonEditorCreator.h SuJsonEditorCreator.cpp
    SuJsonHighlighter.h SuJsonHighlighter.cpp
    SuJsonTreeSitter.h SuJsonTreeSitter.cpp
)

set_target_properties(${TARGET} PROPERTIES
    POSITION_INDEPENDENT_CODE ON
)
gusu_mark_language_plugin(${TARGET} json)

qt_add_resources(${TARGET} "json_treesitter"
    PREFIX "/gusu"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}"
    FILES
        treesitter/json/highlights.scm
        treesitter/json/folds.scm
)

target_link_libraries(${TARGET} PRIVATE
    QCW::qcw
    QCWDOCK::qcwdocking
    gusucore
    gusuplugincontracts
    treesitterruntime
    treesitterjson
    Qt6::Widgets
)

add_custom_command(TARGET ${TARGET} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/bin/plugins"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "$<TARGET_FILE:${TARGET}>" "${CMAKE_BINARY_DIR}/bin/plugins/"
    COMMENT "Deploying ${TARGET} to bin/plugins"
)
