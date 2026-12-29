# The t command: which files it tests, and when it warns that damage can go unnoticed.
file(REMOVE_RECURSE ${WORK_DIR})
file(MAKE_DIRECTORY ${WORK_DIR})

function(make_cabinet)
    execute_process(COMMAND ${MAKE_CABINET} ${ARGN} WORKING_DIRECTORY ${WORK_DIR} RESULT_VARIABLE result)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "Failed to create the cabinet: ${result}")
    endif()
endfunction()

# check(<exit code> <number of files> <warning, or empty> <options and file names>...)
function(check expected_result count warning options)
    separate_arguments(options)
    execute_process(COMMAND ${UNSHIELD} ${options} t data1.cab ${ARGN}
        WORKING_DIRECTORY ${WORK_DIR}
        RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE errors)
    set(description "${options} t ${ARGN}")
    if(NOT result EQUAL expected_result)
        message(SEND_ERROR "${description}: exit code ${result}: ${output}${errors}")
    endif()
    if(NOT output MATCHES " ${count} files")
        message(SEND_ERROR "${description}: expected ${count} files: ${output}")
    endif()
    if(warning STREQUAL "" AND errors MATCHES "Warning" OR NOT errors MATCHES "${warning}")
        message(SEND_ERROR "${description}: expected warning '${warning}', got: ${errors}")
    endif()
endfunction()

make_cabinet(5)
check(0 2 "Warning: This cabinet has no checksums" "")
check(0 1 "Warning: This cabinet has no checksums" "" b.txt)
check(0 0 "" "" missing.txt)

make_cabinet(5 damaged)
check(0 2 "Warning: This cabinet has no checksums" "")

make_cabinet(6)
check(0 2 "" "")
check(0 2 "Warning: Checksums are not verified with the -O option" "-O")
check(0 2 "Warning: Checksums are not verified with the -r option" "-r")

make_cabinet(6 damaged)
check(1 1 "" "")
check(0 1 "" "" a.txt)
check(1 0 "" "" b.txt)

# Nothing is saved
file(GLOB names RELATIVE ${WORK_DIR} ${WORK_DIR}/*)
if(NOT names STREQUAL "data1.cab")
    message(SEND_ERROR "Unexpected files: ${names}")
endif()
