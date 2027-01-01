# SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
# SPDX-License-Identifier: BSD-3-Clause
#
# Portable startup probe: launch an application in a workspace, require it to stay alive for
# the probe interval, then terminate it. CMake's TIMEOUT is used instead of GNU timeout(1),
# which macOS does not provide by default.

foreach(variable IN ITEMS APP WORKSPACE WORKSPACE_DIR)
    if(NOT DEFINED ${variable} OR "${${variable}}" STREQUAL "")
        message(FATAL_ERROR "app_startup.cmake: missing -D${variable}=...")
    endif()
endforeach()

file(REMOVE_RECURSE "${WORKSPACE_DIR}")

execute_process(
    COMMAND "${APP}" --workspace "${WORKSPACE}"
    TIMEOUT 3
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
)

if(NOT result STREQUAL "Process terminated due to timeout")
    message(FATAL_ERROR
        "Application exited before the startup probe timeout (${result}).\n${output}${error}")
endif()
