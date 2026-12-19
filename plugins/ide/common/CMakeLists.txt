# Shared IDE-profile window: Build/Run/Debug menus, main toolbar and navigation history.
# This is a static library, not a plugin: the C/C++ and Rust profile plugins link it, so the
# window is not duplicated and gusucore stays free of IDE-profile policy.
set(TARGET gusuidewindow)

add_library(${TARGET} STATIC
    SuIdeWindow.h
    SuIdeWindow.cpp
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
    QCWDOCK::qcwdocking
    gusucore
    gusuplugincontracts
    Qt6::Widgets
)
