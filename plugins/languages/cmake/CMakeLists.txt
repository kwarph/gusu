set(TARGET gscmake)

qt_add_plugin(${TARGET}
    PluginInfo.h
    gscmake.json
    SuCmakeEditor.h SuCmakeEditor.cpp
    SuCmakeEditorCreator.h SuCmakeEditorCreator.cpp
    SuCmakeFileModel.h SuCmakeFileModel.cpp
    SuCmakeHighlighter.h SuCmakeHighlighter.cpp
    SuCmakeTreeSitter.h SuCmakeTreeSitter.cpp
    SuCmakeOutlineModel.h SuCmakeOutlineModel.cpp
    SuCmakeOutlineProxyModel.h SuCmakeOutlineProxyModel.cpp
    SuCmakeProjectSync.h SuCmakeProjectSync.cpp
)

set_target_properties(${TARGET} PROPERTIES
    POSITION_INDEPENDENT_CODE ON
)
gusu_mark_language_plugin(${TARGET} cmake)

# The curated highlights query and the upstream folds query are CMake language data: they ship
# with the language plugin, not with gusucore.
qt_add_resources(${TARGET} "cmake_treesitter"
    PREFIX "/gusu"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}"
    FILES
        treesitter/cmake/highlights.scm
        treesitter/cmake/folds.scm
)

target_link_libraries(${TARGET} PRIVATE
    QCW::qcw
    QCWDOCK::qcwdocking
    gusucore
    gusuplugincontracts
    treesitterruntime
    treesittercmake
    Qt6::Widgets
)

add_custom_command(TARGET ${TARGET} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/bin/plugins"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "$<TARGET_FILE:${TARGET}>" "${CMAKE_BINARY_DIR}/bin/plugins/"
    COMMENT "Deploying ${TARGET} to bin/plugins"
)
