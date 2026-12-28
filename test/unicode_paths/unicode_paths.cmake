# Open a cabinet, read a file next to it and extract it, all in directories with
# characters that are not in one Windows code page.
set(cabinet ${WORK_DIR}/入力-é)
set(out ${WORK_DIR}/出力-ж)
file(REMOVE_RECURSE ${WORK_DIR})
file(MAKE_DIRECTORY ${cabinet}/dir ${out})
file(COPY ${DATA_DIR}/data1.cab DESTINATION ${cabinet})
configure_file(${DATA_DIR}/good.bin ${cabinet}/dir/file.txt COPYONLY)

execute_process(
    COMMAND ${UNSHIELD} -d ${out}/ü x ${cabinet}/data1.cab
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE errors
    ENCODING UTF-8
)
if(NOT result EQUAL 0 OR NOT output MATCHES "extracting: [^\n]*/出力-ж/ü/group/dir/file.txt")
    message(SEND_ERROR "Exit code ${result}: ${output}${errors}")
endif()

execute_process(COMMAND ${CMAKE_COMMAND} -E compare_files ${out}/ü/group/dir/file.txt ${DATA_DIR}/new.txt
    RESULT_VARIABLE result)
file(GLOB names RELATIVE ${out} ${out}/*)
if(NOT result EQUAL 0 OR NOT names STREQUAL "ü")
    message(SEND_ERROR "The file is not in ${out}/ü. Found: ${names}")
endif()
