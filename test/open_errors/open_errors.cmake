# The reason why a cabinet cannot be opened must be printed without -D, and
# must name data1.hdr only when that file is missing.
file(REMOVE_RECURSE ${WORK_DIR})
file(MAKE_DIRECTORY ${WORK_DIR}/missing ${WORK_DIR}/damaged)
file(COPY ${CABINET} DESTINATION ${WORK_DIR}/missing)
file(COPY ${DAMAGED_CABINET} DESTINATION ${WORK_DIR}/damaged)

function(check directory expected unexpected)
    execute_process(
        COMMAND ${UNSHIELD} ${ARGN} l data1.cab
        WORKING_DIRECTORY ${WORK_DIR}/${directory}
        RESULT_VARIABLE result
        ERROR_VARIABLE errors
    )
    if(NOT result EQUAL 1)
        message(SEND_ERROR "${directory}: expected exit code 1, got ${result}")
    endif()
    if(NOT errors MATCHES "${expected}")
        message(SEND_ERROR "${directory}: expected '${expected}' in: ${errors}")
    endif()
    if(errors MATCHES "${unexpected}")
        message(SEND_ERROR "${directory}: did not expect '${unexpected}' in: ${errors}")
    endif()
endfunction()

set(missing "data1\\.cab does not contain the list of files.*data1\\.hdr")
check(missing "${missing}" "CAB descriptor")
check(missing "${missing}" "CAB descriptor" -D 1)
check(damaged "out of bounds" "data1\\.hdr")
