qt_add_executable(gusu_python
    main.cpp
)

target_link_libraries(gusu_python PRIVATE
    QCW::qcw
    QCWDOCK::qcwdocking
    Qt6::Widgets
    gusucore
    gusuplugincontracts
)

gusu_add_app_icon(gusu_python gusu_python)

set_target_properties(gusu_python PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    WIN32_EXECUTABLE TRUE
)

install(TARGETS gusu_python
    RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
    BUNDLE DESTINATION "${CMAKE_INSTALL_BINDIR}"
)

add_dependencies(gusu_python gusu_deploy_qcw_data)
