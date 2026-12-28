add_test(
    NAME existing_output
    COMMAND ${CMAKE_COMMAND}
        -DUNSHIELD=$<TARGET_FILE:unshield>
        -DDATA_DIR=${CMAKE_CURRENT_SOURCE_DIR}/data
        -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/work
        -P ${CMAKE_CURRENT_SOURCE_DIR}/existing_output.cmake
)
set_property(TEST existing_output PROPERTY ENVIRONMENT_MODIFICATION PATH=path_list_append:$<TARGET_RUNTIME_DLL_DIRS:unshield>)
