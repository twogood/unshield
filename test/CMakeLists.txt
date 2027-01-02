set(MD5SUM_CMAKE ${CMAKE_CURRENT_SOURCE_DIR}/md5sum.cmake)
set(TESTS_WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/test_tmp_dir)

add_executable(test_split_volume split_volume.c)
target_link_libraries(test_split_volume PRIVATE libunshield ZLIB::ZLIB)
file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/split_volume)
add_test(NAME split_volume COMMAND test_split_volume
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/split_volume)
set_tests_properties(split_volume PROPERTIES TIMEOUT 10)
set_property(TEST split_volume PROPERTY ENVIRONMENT_MODIFICATION PATH=path_list_append:$<TARGET_RUNTIME_DLL_DIRS:test_split_volume>)

add_executable(test_file_groups file_groups.c)
target_link_libraries(test_file_groups PRIVATE libunshield)
file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/file_groups)
add_test(NAME file_groups COMMAND test_file_groups
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/file_groups)
set_property(TEST file_groups PROPERTY ENVIRONMENT_MODIFICATION PATH=path_list_append:$<TARGET_RUNTIME_DLL_DIRS:test_file_groups>)

add_executable(test_file_entries file_entries.c)
target_link_libraries(test_file_entries PRIVATE libunshield)
file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/file_entries)
add_test(NAME file_entries COMMAND test_file_entries
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/file_entries)
set_property(TEST file_entries PROPERTY ENVIRONMENT_MODIFICATION PATH=path_list_append:$<TARGET_RUNTIME_DLL_DIRS:test_file_entries>)

add_executable(test_files_next_to_cabinet files_next_to_cabinet.c)
target_link_libraries(test_files_next_to_cabinet PRIVATE libunshield ZLIB::ZLIB)
file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/files_next_to_cabinet/cabinet/DISC/Sub/dir
    ${CMAKE_CURRENT_BINARY_DIR}/files_next_to_cabinet/cabinet/dir)
add_test(NAME files_next_to_cabinet COMMAND test_files_next_to_cabinet
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/files_next_to_cabinet)
set_property(TEST files_next_to_cabinet PROPERTY ENVIRONMENT_MODIFICATION PATH=path_list_append:$<TARGET_RUNTIME_DLL_DIRS:test_files_next_to_cabinet>)

add_executable(test_large_cabinet large_cabinet.c)
target_link_libraries(test_large_cabinet PRIVATE libunshield)
file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/large_cabinet ${CMAKE_CURRENT_BINARY_DIR}/large_file)
add_test(NAME large_cabinet COMMAND test_large_cabinet
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/large_cabinet)
# Reads more than 4 GB, which takes minutes with MSVC. CI skips the label "slow" there in pull requests.
add_test(NAME large_file COMMAND test_large_cabinet slow
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/large_file)
set_tests_properties(large_file PROPERTIES LABELS slow)
set_tests_properties(large_cabinet large_file PROPERTIES SKIP_RETURN_CODE 77)
set_property(TEST large_cabinet large_file PROPERTY ENVIRONMENT_MODIFICATION PATH=path_list_append:$<TARGET_RUNTIME_DLL_DIRS:test_large_cabinet>)

add_executable(test_setup_exe setup_exe.c)
target_link_libraries(test_setup_exe PRIVATE libunshield)
file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/setup_exe)
add_test(NAME setup_exe COMMAND test_setup_exe
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/setup_exe)
set_property(TEST setup_exe PROPERTY ENVIRONMENT_MODIFICATION PATH=path_list_append:$<TARGET_RUNTIME_DLL_DIRS:test_setup_exe>)

add_executable(test_timestamps timestamps.c)
target_link_libraries(test_timestamps PRIVATE libunshield)
add_test(NAME timestamps
    COMMAND ${CMAKE_COMMAND}
        -DUNSHIELD=$<TARGET_FILE:unshield>
        -DPROBE=$<TARGET_FILE:test_timestamps>
        -DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/timestamps
        -DPOINTER_SIZE=${CMAKE_SIZEOF_VOID_P}
        -P ${CMAKE_CURRENT_SOURCE_DIR}/timestamps.cmake)
set_tests_properties(timestamps PROPERTIES ENVIRONMENT "TZ=UTC0"
    ENVIRONMENT_MODIFICATION PATH=path_list_append:$<TARGET_RUNTIME_DLL_DIRS:test_timestamps>)

add_subdirectory(existing_output)
add_subdirectory(names)
add_subdirectory(open_errors)
add_subdirectory(security)
add_subdirectory(test_command)
add_subdirectory(unicode_paths)
add_subdirectory(v0/avigomanager)
add_subdirectory(v0/baldurs_gate_patch_v1_1_4315_international)
add_subdirectory(v0/the-feeble-files-spanish)
add_subdirectory(v0/wireplay)
add_subdirectory(v5/CVE-2015-1386)
add_subdirectory(v5/stack_memory_file)
