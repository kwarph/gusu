set(TARGET gsrusteditor)

qt_add_plugin(${TARGET}
    PluginInfo.h
    gsrusteditor.json
    SuRustEditor.h SuRustEditor.cpp
    SuRustEditorCreator.h SuRustEditorCreator.cpp
    SuRustHighlighter.h SuRustHighlighter.cpp
    SuRustOutlineModel.h SuRustOutlineModel.cpp
    SuRustOutlineProxyModel.h SuRustOutlineProxyModel.cpp
    SuRustSnapshotHighlighter.h SuRustSnapshotHighlighter.cpp
    SuRustTreeSitter.h SuRustTreeSitter.cpp
)

set_target_properties(${TARGET} PROPERTIES
    POSITION_INDEPENDENT_CODE ON
)
gusu_mark_language_plugin(${TARGET} rust)

# The curated highlights and folds queries are Rust language data and ship with the plugin.
qt_add_resources(${TARGET} "rust_treesitter"
    PREFIX "/gusu"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}"
    FILES
        treesitter/rust/highlights.scm
        treesitter/rust/folds.scm
)

target_link_libraries(${TARGET} PRIVATE
    QCW::qcw
    QCWDOCK::qcwdocking
    gusucore
    gusuplugincontracts
    treesitterruntime
    treesitterrust
    Qt6::Widgets
)

add_custom_command(TARGET ${TARGET} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/bin/plugins"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "$<TARGET_FILE:${TARGET}>" "${CMAKE_BINARY_DIR}/bin/plugins/"
    COMMENT "Deploying ${TARGET} to bin/plugins"
)
