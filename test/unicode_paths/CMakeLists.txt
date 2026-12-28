add_test(
    NAME unicode_paths
    COMMAND ${CMAKE_COMMAND}
        -DUNSHIELD=$<TARGET_FILE:unshield>
        -DDATA_DIR=${CMAKE_CURRENT_SOURCE_DIR}/../existing_output/data
        -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/work
        -P ${CMAKE_CURRENT_SOURCE_DIR}/unicode_paths.cmake
)
set_property(TEST unicode_paths PROPERTY ENVIRONMENT_MODIFICATION PATH=path_list_append:$<TARGET_RUNTIME_DLL_DIRS:unshield>)
