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
gusu_mark_language_plugin(${TARGET} shell)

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

add_custom_command(TARGET ${TARGET} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/bin/plugins"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "$<TARGET_FILE:${TARGET}>" "${CMAKE_BINARY_DIR}/bin/plugins/"
    COMMENT "Deploying ${TARGET} to bin/plugins"
)
