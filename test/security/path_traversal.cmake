# The cabinet has files with the names ../../victim.txt and
# ../../out-other/victim.txt in the file group "group".  Extracting them must
# neither write nor remove the files with those names outside the output
# directory "out".
file(REMOVE_RECURSE ${WORK_DIR})
file(MAKE_DIRECTORY ${WORK_DIR}/out)
file(WRITE ${WORK_DIR}/victim.txt "keep")
file(WRITE ${WORK_DIR}/out-other/victim.txt "keep")

execute_process(
    COMMAND ${UNSHIELD} -d ${WORK_DIR}/out x ${CABINET}
    RESULT_VARIABLE result
    ERROR_VARIABLE errors
)

foreach(name victim.txt out-other/victim.txt)
    if(NOT EXISTS ${WORK_DIR}/${name})
        message(SEND_ERROR "${name} was removed")
    else()
        file(READ ${WORK_DIR}/${name} text)
        if(NOT text STREQUAL "keep")
            message(SEND_ERROR "${name} was changed")
        endif()
    endif()
endforeach()

string(REGEX MATCHALL "directory traversal" refused "${errors}")
list(LENGTH refused count)
if(result EQUAL 0 OR NOT count EQUAL 2)
    message(SEND_ERROR "Expected two refused files, got ${count}, exit code ${result}: ${errors}")
endif()
