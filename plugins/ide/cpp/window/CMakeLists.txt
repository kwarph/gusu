set(TARGET gscppwindow)

qt_add_plugin(${TARGET}
    PluginInfo.h
    gscppwindow.json
    SuCppWindow.h SuCppWindow.cpp
    SuCppWindowCreator.h SuCppWindowCreator.cpp
    SuCppNewFile.h SuCppNewFile.cpp
    SuCppNewFileDialog.h SuCppNewFileDialog.cpp
)

set_target_properties(${TARGET} PROPERTIES
    POSITION_INDEPENDENT_CODE ON
)
gusu_deploy_plugin(${TARGET} "lib/gusu/plugins/gusucpp")
target_link_libraries(${TARGET} PRIVATE
    QCW::qcw
    QCWDOCK::qcwdocking
    gusucore
    gscppcommon
    gusuplugincontracts
    gusuidewindow
    Qt6::Widgets
)

target_include_directories(${TARGET} PRIVATE
    ../common
)
