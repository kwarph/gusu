set(TARGET gspythoneditor)

qt_add_plugin(${TARGET}
    PluginInfo.h
    gspythoneditor.json
    SuPythonEditor.h SuPythonEditor.cpp
    SuPythonEditorCreator.h SuPythonEditorCreator.cpp
    SuPythonHighlighter.h SuPythonHighlighter.cpp
    SuPythonOutlineModel.h SuPythonOutlineModel.cpp
    SuPythonOutlineProxyModel.h SuPythonOutlineProxyModel.cpp
    SuPythonSnapshotHighlighter.h SuPythonSnapshotHighlighter.cpp
    SuPythonTreeSitter.h SuPythonTreeSitter.cpp
    SuPythonTreeSitterHighlighter.h SuPythonTreeSitterHighlighter.cpp
)

set_target_properties(${TARGET} PROPERTIES
    POSITION_INDEPENDENT_CODE ON
)
gusu_deploy_plugin(${TARGET} "lib/gusu/plugins/gusucommon")
# The curated highlights and folds queries are Python language data and ship with the plugin.
qt_add_resources(${TARGET} "python_treesitter"
    PREFIX "/gusu"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}"
    FILES
        treesitter/python/highlights.scm
        treesitter/python/folds.scm
)

target_link_libraries(${TARGET} PRIVATE
    QCW::qcw
    QCWDOCK::qcwdocking
    gusucore
    gusuplugincontracts
    gusuPythonCommon
    treesitterruntime
    treesitterpython
    Qt6::Widgets
)
