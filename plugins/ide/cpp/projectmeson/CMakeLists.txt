set(TARGET gscppmesonproject)

qt_add_plugin(${TARGET}
    PluginInfo.h
    gscppmesonproject.json
    SuCppMesonProjectCreator.h SuCppMesonProjectCreator.cpp
)

set_target_properties(${TARGET} PROPERTIES
    POSITION_INDEPENDENT_CODE ON
)
gusu_mark_ide_plugin(${TARGET} cpp)

target_link_libraries(${TARGET} PRIVATE
    QCW::qcw
    QCWDOCK::qcwdocking
    gusucore
    gusuplugincontracts
    gscppcommon
    Qt6::Widgets
)

target_include_directories(${TARGET} PRIVATE
    ../common
)

add_custom_command(TARGET ${TARGET} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/bin/plugins"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "$<TARGET_FILE:${TARGET}>" "${CMAKE_BINARY_DIR}/bin/plugins/"
    COMMENT "Deploying ${TARGET} to bin/plugins"
)
