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

# The Rust product owns its plugin set: language/shared plugins and the Rust IDE profile are
# copied to bin/rust/plugins by the plugin helpers; the canonical bin/plugins remains for tests
# and for gusu_cpp. Keeping the executable in its own directory makes QcwWorkbench load only
# this product's plugins.
set_target_properties(gusu_rust PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/rust"
)

install(TARGETS gusu_rust RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}/rust")

add_dependencies(gusu_rust gusu_deploy_qcw_data)
add_custom_command(TARGET gusu_rust POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/bin/rust/translations"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/bin/rust/themes"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_BINARY_DIR}/bin/translations" "${CMAKE_BINARY_DIR}/bin/rust/translations"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_BINARY_DIR}/bin/themes" "${CMAKE_BINARY_DIR}/bin/rust/themes"
    COMMENT "Deploying Rust IDE translations and themes"
)
