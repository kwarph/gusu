qt_add_executable(gusu_rust
    main.cpp
)

target_link_libraries(gusu_rust PRIVATE
    QCW::qcw
    QCWDOCK::qcwdocking
    Qt6::Widgets
    gusucore
    gusuplugincontracts
)

gusu_add_app_icon(gusu_rust gusu_rust)

set_target_properties(gusu_rust PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    WIN32_EXECUTABLE TRUE
)

install(TARGETS gusu_rust
    RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
    BUNDLE DESTINATION "${CMAKE_INSTALL_BINDIR}"
)

add_dependencies(gusu_rust gusu_deploy_qcw_data)
