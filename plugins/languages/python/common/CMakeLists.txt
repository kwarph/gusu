# Python-specific helpers shared by the language plugins and the Python IDE profile.
# This is a static library, not a plugin: it owns no product policy.
set(TARGET gusuPythonCommon)

add_library(${TARGET} STATIC
    SuPythonInterpreterScanner.h SuPythonInterpreterScanner.cpp
    SuPythonExecution.h SuPythonExecution.cpp
    SuPythonRunConfiguration.h SuPythonRunConfiguration.cpp
    SuPythonTool.h SuPythonTool.cpp
)

set_target_properties(${TARGET} PROPERTIES
    POSITION_INDEPENDENT_CODE ON
    AUTOMOC ON
)

target_include_directories(${TARGET} PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}"
)

target_link_libraries(${TARGET} PUBLIC
    QCW::qcw
    gusucore
    Qt6::Core
)
