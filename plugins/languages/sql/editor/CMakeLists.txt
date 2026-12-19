set(TARGET gsqleditor)

qt_add_plugin(${TARGET}
    PluginInfo.h
    gsqleditor.json
    SuSqlEditor.h SuSqlEditor.cpp
    SuSqlEditorCreator.h SuSqlEditorCreator.cpp
    SuSqlHighlighter.h SuSqlHighlighter.cpp
    SuSqlOutlineModel.h SuSqlOutlineModel.cpp
    SuSqlOutlineProxyModel.h SuSqlOutlineProxyModel.cpp
    SuSqlTreeSitter.h SuSqlTreeSitter.cpp
)

set_target_properties(${TARGET} PROPERTIES
    POSITION_INDEPENDENT_CODE ON
)
gusu_mark_language_plugin(${TARGET} sql)

qt_add_resources(${TARGET} "sql_treesitter"
    PREFIX "/gusu"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}"
    FILES
        treesitter/sql/highlights.scm
        treesitter/sql/folds.scm
)

target_link_libraries(${TARGET} PRIVATE
    QCW::qcw
    QCWDOCK::qcwdocking
    gusucore
    gusuplugincontracts
    treesitterruntime
    treesitterSql
    Qt6::Widgets
)

add_custom_command(TARGET ${TARGET} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/bin/plugins"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "$<TARGET_FILE:${TARGET}>" "${CMAKE_BINARY_DIR}/bin/plugins/"
    COMMENT "Deploying ${TARGET} to bin/plugins"
)
