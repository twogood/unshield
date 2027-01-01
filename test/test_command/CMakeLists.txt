add_executable(make_test_command_cabinet make_cabinet.c)
add_test(
    NAME test_command
    COMMAND ${CMAKE_COMMAND}
        -DUNSHIELD=$<TARGET_FILE:unshield>
        -DMAKE_CABINET=$<TARGET_FILE:make_test_command_cabinet>
        -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/work
        -P ${CMAKE_CURRENT_SOURCE_DIR}/test_command.cmake
)
set_property(TEST test_command PROPERTY ENVIRONMENT_MODIFICATION PATH=path_list_append:$<TARGET_RUNTIME_DLL_DIRS:unshield>)

add_test(
    NAME leftover_header
    COMMAND ${CMAKE_COMMAND}
        -DUNSHIELD=$<TARGET_FILE:unshield>
        -DMAKE_CABINET=$<TARGET_FILE:make_test_command_cabinet>
        -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/leftover_header_work
        -P ${CMAKE_CURRENT_SOURCE_DIR}/leftover_header.cmake
)
set_property(TEST leftover_header PROPERTY ENVIRONMENT_MODIFICATION PATH=path_list_append:$<TARGET_RUNTIME_DLL_DIRS:unshield>)
