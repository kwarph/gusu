set(TARGET gsmesoneditor)

qt_add_plugin(${TARGET}
    PluginInfo.h
    gsmesoneditor.json
    SuMesonEditor.h SuMesonEditor.cpp
    SuMesonEditorCreator.h SuMesonEditorCreator.cpp
    SuMesonTreeSitter.h SuMesonTreeSitter.cpp
    SuMesonFileModel.h SuMesonFileModel.cpp
    SuMesonProjectSync.h SuMesonProjectSync.cpp
)

set_target_properties(${TARGET} PROPERTIES
    POSITION_INDEPENDENT_CODE ON
)
gusu_deploy_plugin(${TARGET} "lib/gusu/plugins/gusucommon")
qt_add_resources(${TARGET} "meson_treesitter"
    PREFIX "/gusu"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}"
    FILES
        treesitter/meson/highlights.scm
        treesitter/meson/folds.scm
)

target_link_libraries(${TARGET} PRIVATE
    QCW::qcw
    QCWDOCK::qcwdocking
    gusucore
    gusuplugincontracts
    treesitterruntime
    treesittermeson
    Qt6::Widgets
)
