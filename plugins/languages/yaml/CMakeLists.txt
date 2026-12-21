set(TARGET gsyamleditor)

qt_add_plugin(${TARGET}
    PluginInfo.h
    gsyamleditor.json
    SuYamlEditor.h SuYamlEditor.cpp
    SuYamlEditorCreator.h SuYamlEditorCreator.cpp
    SuYamlHighlighter.h SuYamlHighlighter.cpp
    SuYamlTreeSitter.h SuYamlTreeSitter.cpp
)

set_target_properties(${TARGET} PROPERTIES
    POSITION_INDEPENDENT_CODE ON
)
gusu_deploy_plugin(${TARGET} "lib/gusu/plugins/gusucommon")
qt_add_resources(${TARGET} "yaml_treesitter"
    PREFIX "/gusu"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}"
    FILES
        treesitter/yaml/highlights.scm
        treesitter/yaml/folds.scm
)

target_link_libraries(${TARGET} PRIVATE
    QCW::qcw
    QCWDOCK::qcwdocking
    gusucore
    gusuplugincontracts
    treesitterruntime
    treesitteryaml
    Qt6::Widgets
)
