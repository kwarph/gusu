set(TARGET gscppsupport)

qt_add_plugin(${TARGET}
    PluginInfo.h
    gscppsupport.json
    SuCppSupport.h SuCppSupport.cpp
    SuCppTemplatesPreferencesPage.h SuCppTemplatesPreferencesPage.cpp
    SuCppOutlinePreferencesPage.h SuCppOutlinePreferencesPage.cpp
    SuCppFileHeaderPreferencesPage.h SuCppFileHeaderPreferencesPage.cpp
    SuCppFileNamingPreferencesPage.h SuCppFileNamingPreferencesPage.cpp
)

set_target_properties(${TARGET} PROPERTIES
    POSITION_INDEPENDENT_CODE ON
)
gusu_mark_language_plugin(${TARGET} cpp)

target_link_libraries(${TARGET} PRIVATE
    QCW::qcw
    QCWDOCK::qcwdocking
    gusucore
    gscppcommon
    gusuplugincontracts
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
