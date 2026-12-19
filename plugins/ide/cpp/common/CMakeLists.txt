set(TARGET gscppcommon)

add_library(${TARGET} STATIC
    SuCppProjectCreator.cpp SuCppProjectCreator.h
    SuCppProjectCreatingPanel.cpp SuCppProjectCreatingPanel.h
    SuCppFileNaming.cpp SuCppFileNaming.h
    SuCppProjectTypes.h
)

set_target_properties(${TARGET} PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    POSITION_INDEPENDENT_CODE ON # -fPIC
)

target_link_libraries(${TARGET} PRIVATE
    gusucore
    gusuplugincontracts
    Qt6::Widgets
)

target_include_directories(${TARGET} PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/gusu>
)

target_compile_definitions(${TARGET} PRIVATE QT_DEPRECATED_WARNINGS)
