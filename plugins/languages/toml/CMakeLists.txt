set(TARGET gstomleditor)

qt_add_plugin(${TARGET}
    PluginInfo.h
    gstomleditor.json
    SuTomlEditor.h SuTomlEditor.cpp
    SuTomlEditorCreator.h SuTomlEditorCreator.cpp
    SuTomlTreeSitter.h SuTomlTreeSitter.cpp
)

set_target_properties(${TARGET} PROPERTIES
    POSITION_INDEPENDENT_CODE ON
)
gusu_deploy_plugin(${TARGET} "lib/gusu/plugins/gusucommon")
qt_add_resources(${TARGET} "toml_treesitter"
    PREFIX "/gusu"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}"
    FILES
        treesitter/toml/highlights.scm
        treesitter/toml/folds.scm
)

target_link_libraries(${TARGET} PRIVATE
    QCW::qcw
    QCWDOCK::qcwdocking
    gusucore
    gusuplugincontracts
    treesitterruntime
    treesittertoml
    Qt6::Widgets
)
