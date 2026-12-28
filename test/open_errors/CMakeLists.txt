add_test(
    NAME open_errors
    COMMAND ${CMAKE_COMMAND}
        -DUNSHIELD=$<TARGET_FILE:unshield>
        -DCABINET=${CMAKE_CURRENT_SOURCE_DIR}/../v5/CVE-2015-1386/data1.cab
        -DDAMAGED_CABINET=${CMAKE_CURRENT_SOURCE_DIR}/../security/data/component_list_oob/data1.cab
        -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/work
        -P ${CMAKE_CURRENT_SOURCE_DIR}/open_errors.cmake
)
set_property(TEST open_errors PROPERTY ENVIRONMENT_MODIFICATION PATH=path_list_append:$<TARGET_RUNTIME_DLL_DIRS:unshield>)
