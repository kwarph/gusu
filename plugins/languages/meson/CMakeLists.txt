set(TARGET gscmeson)

qt_add_plugin(${TARGET}
    PluginInfo.h
    gscmeson.json
    SuMesonEditor.h SuMesonEditor.cpp
    SuMesonEditorCreator.h SuMesonEditorCreator.cpp
    SuMesonTreeSitter.h SuMesonTreeSitter.cpp
    SuMesonFileModel.h SuMesonFileModel.cpp
    SuMesonProjectSync.h SuMesonProjectSync.cpp
)

set_target_properties(${TARGET} PROPERTIES
    POSITION_INDEPENDENT_CODE ON
)
gusu_mark_language_plugin(${TARGET} meson)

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

add_custom_command(TARGET ${TARGET} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/bin/plugins"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "$<TARGET_FILE:${TARGET}>" "${CMAKE_BINARY_DIR}/bin/plugins/"
    COMMENT "Deploying ${TARGET} to bin/plugins"
)
