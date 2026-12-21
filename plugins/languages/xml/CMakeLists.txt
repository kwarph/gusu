set(TARGET gsxmleditor)

qt_add_plugin(${TARGET}
    PluginInfo.h
    gsxmleditor.json
    SuXmlEditor.h SuXmlEditor.cpp
    SuXmlEditorCreator.h SuXmlEditorCreator.cpp
    SuXmlTreeSitter.h SuXmlTreeSitter.cpp
)

set_target_properties(${TARGET} PROPERTIES
    POSITION_INDEPENDENT_CODE ON
)
gusu_deploy_plugin(${TARGET} "lib/gusu/plugins/gusucommon")
qt_add_resources(${TARGET} "xml_treesitter"
    PREFIX "/gusu"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}"
    FILES
        treesitter/xml/highlights.scm
        treesitter/xml/folds.scm
)

target_link_libraries(${TARGET} PRIVATE
    QCW::qcw
    QCWDOCK::qcwdocking
    gusucore
    gusuplugincontracts
    treesitterruntime
    treesitterxml
    Qt6::Widgets
)
