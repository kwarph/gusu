qt_add_executable(gusu_cpp
    main.cpp
)

target_link_libraries(gusu_cpp PRIVATE
    QCW::qcw
    QCWDOCK::qcwdocking
    Qt6::Widgets
    gusucore
    gusuplugincontracts
)

set_target_properties(gusu_cpp PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

install(TARGETS gusu_cpp RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
