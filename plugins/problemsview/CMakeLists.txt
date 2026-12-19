set(TARGET gsproblemsview)

qt_add_plugin(${TARGET}
    PluginInfo.h
    SuProblemsModel.h SuProblemsModel.cpp
    SuProblemsView.h SuProblemsView.cpp
    SuProblemsViewCreator.h SuProblemsViewCreator.cpp
    gsproblemsview.json
)

set_target_properties(${TARGET} PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_link_libraries(${TARGET} PRIVATE
    QCW::qcw
    gusucore
    gusuplugincontracts
    Qt6::Widgets
)

add_custom_command(TARGET ${TARGET} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/bin/plugins"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "$<TARGET_FILE:${TARGET}>" "${CMAKE_BINARY_DIR}/bin/plugins/"
    COMMENT "Deploying ${TARGET} to bin/plugins"
)

gusu_mark_shared_plugin(${TARGET})
