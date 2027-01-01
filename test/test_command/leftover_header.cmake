# A .hdr file from another build must not be used if the .cab file has its own header.
file(REMOVE_RECURSE ${WORK_DIR})
file(MAKE_DIRECTORY ${WORK_DIR})

function(make_cabinet)
    execute_process(COMMAND ${MAKE_CABINET} ${ARGN} WORKING_DIRECTORY ${WORK_DIR} RESULT_VARIABLE result)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "Failed to create the cabinet: ${result}")
    endif()
endfunction()

# check(<expected version> <file to open>)
function(check version name)
    execute_process(COMMAND ${UNSHIELD} -D 3 t ${name}
        WORKING_DIRECTORY ${WORK_DIR}
        RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE errors)
    if(NOT result EQUAL 0 OR NOT output MATCHES " 2 files")
        message(SEND_ERROR "${name}: exit code ${result}: ${output}${errors}")
    endif()
    if(NOT "${output}${errors}" MATCHES "handled as major version ${version}")
        message(SEND_ERROR "${name}: expected the header of version ${version}: ${output}${errors}")
    endif()
endfunction()

make_cabinet(6)
file(RENAME ${WORK_DIR}/data1.cab ${WORK_DIR}/data1.hdr)
make_cabinet(5)
check(5 data1.cab)
check(5 data1.hdr)

# Without a descriptor in the .cab file, the .hdr file is needed, also if the versions differ
make_cabinet(5 volume)
check(6 data1.cab)
