set(TARGET gscppeditor)

qt_add_plugin(${TARGET}
    PluginInfo.h
    gscppeditor.json
    SuCppEditor.h SuCppEditor.cpp
    SuCppHighlighter.h SuCppHighlighter.cpp
    SuCppSnapshotHighlighter.h SuCppSnapshotHighlighter.cpp
    SuCppTreeSitter.h SuCppTreeSitter.cpp
    SuCppTreeSitterHighlighter.h SuCppTreeSitterHighlighter.cpp
    SuCppOutlineDisplay.h SuCppOutlineDisplay.cpp
    SuCppOutlineHeaderCache.h SuCppOutlineHeaderCache.cpp
    SuCppOutlineMetadata.h SuCppOutlineMetadata.cpp
    SuCppOutlineModel.h SuCppOutlineModel.cpp
    SuCppOutlineProxyModel.h SuCppOutlineProxyModel.cpp
    SuCppFilePair.h SuCppFilePair.cpp
    SuCppIncludeSync.h SuCppIncludeSync.cpp
    SuCppIncludeUpdater.h SuCppIncludeUpdater.cpp
    SuCppEditorCreator.h SuCppEditorCreator.cpp
    SuCppEditorSettings.h
    SuCppEditorPreferencesPage.h SuCppEditorPreferencesPage.cpp
)

set_target_properties(${TARGET} PROPERTIES
    POSITION_INDEPENDENT_CODE ON
)
gusu_mark_language_plugin(${TARGET} cpp)

# The curated highlights query is C++ language data: it ships with the language plugin, not
# with gusucore. The 64 KiB cap and the grammar live in SuCppTreeSitter.cpp.
qt_add_resources(${TARGET} "cppeditor_treesitter"
    PREFIX "/gusu"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}"
    FILES
        treesitter/cpp/highlights.scm
        treesitter/cpp/folds.scm
)

target_link_libraries(${TARGET} PRIVATE
    QCW::qcw
    QCWDOCK::qcwdocking
    gusucore
    gusuplugincontracts
    treesitterruntime
    treesittercpp
    Qt6::Widgets
)

add_custom_command(TARGET ${TARGET} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/bin/plugins"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "$<TARGET_FILE:${TARGET}>" "${CMAKE_BINARY_DIR}/bin/plugins/"
    COMMENT "Deploying ${TARGET} to bin/plugins"
)
