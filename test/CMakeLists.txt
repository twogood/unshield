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

add_executable(test_setup_exe setup_exe.c)
target_link_libraries(test_setup_exe PRIVATE libunshield)
file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/setup_exe)
add_test(NAME setup_exe COMMAND test_setup_exe
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/setup_exe)
set_property(TEST setup_exe PROPERTY ENVIRONMENT_MODIFICATION PATH=path_list_append:$<TARGET_RUNTIME_DLL_DIRS:test_setup_exe>)

add_subdirectory(security)
add_subdirectory(v0/avigomanager)
add_subdirectory(v0/baldurs_gate_patch_v1_1_4315_international)
add_subdirectory(v0/the-feeble-files-spanish)
add_subdirectory(v0/wireplay)
if(APPLE)
    # see https://github.com/twogood/unshield/issues/99
    message(WARNING "TODO: Fix CVE-2015-1386 for Apple platforms")
else()
    add_subdirectory(v5/CVE-2015-1386)
endif()
add_subdirectory(v5/stack_memory_file)
