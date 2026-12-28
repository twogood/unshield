# The cabinet has one compressed file, dir/file.txt, which is stored next to it.
# If it cannot be extracted, a file that was already in the output directory must
# be kept. If it can, the file is replaced. No temporary files are left.
file(REMOVE_RECURSE ${WORK_DIR})
file(MAKE_DIRECTORY ${WORK_DIR}/cabinet/dir)
file(COPY ${DATA_DIR}/data1.cab DESTINATION ${WORK_DIR}/cabinet)
set(source ${WORK_DIR}/cabinet/dir/file.txt)
set(directory ${WORK_DIR}/out/group/dir)
set(target ${directory}/file.txt)
file(WRITE ${target} "old")

function(extract should_succeed expected_file)
    execute_process(
        COMMAND ${UNSHIELD} -d ${WORK_DIR}/out x ${WORK_DIR}/cabinet/data1.cab
        RESULT_VARIABLE result
        OUTPUT_VARIABLE output
        ERROR_VARIABLE output
    )
    if((should_succeed AND NOT result EQUAL 0) OR (NOT should_succeed AND result EQUAL 0))
        message(SEND_ERROR "Exit code ${result}: ${output}")
    endif()

    file(GLOB names RELATIVE ${directory} ${directory}/* ${directory}/.unshield*)
    list(REMOVE_DUPLICATES names)
    list(SORT names)
    if(NOT names STREQUAL "${ARGN}")
        message(SEND_ERROR "Expected ${ARGN}, got ${names}")
    endif()

    execute_process(COMMAND ${CMAKE_COMMAND} -E compare_files ${target} ${expected_file} RESULT_VARIABLE result)
    if(NOT result EQUAL 0)
        message(SEND_ERROR "${target} is not the same as ${expected_file}")
    endif()
endfunction()

file(WRITE ${WORK_DIR}/old.txt "old")

# It is missing, and cannot be decompressed
extract(FALSE ${WORK_DIR}/old.txt file.txt)
configure_file(${DATA_DIR}/bad.bin ${source} COPYONLY)
extract(FALSE ${WORK_DIR}/old.txt file.txt)

# A temporary file of somebody else is not touched
file(WRITE ${directory}/.unshield0.tmp "other")
configure_file(${DATA_DIR}/good.bin ${source} COPYONLY)
extract(TRUE ${DATA_DIR}/new.txt .unshield0.tmp file.txt)
file(READ ${directory}/.unshield0.tmp text)
if(NOT text STREQUAL "other")
    message(SEND_ERROR "The other temporary file was changed")
endif()
file(REMOVE ${directory}/.unshield0.tmp)

if(NOT CMAKE_HOST_WIN32)
    # A symlink is replaced, and the file that it refers to is kept
    file(WRITE ${directory}/other.txt "old")
    file(REMOVE ${target})
    file(CREATE_LINK other.txt ${target} SYMBOLIC)
    extract(TRUE ${DATA_DIR}/new.txt file.txt other.txt)
    file(READ ${directory}/other.txt text)
    if(IS_SYMLINK ${target} OR NOT text STREQUAL "old")
        message(SEND_ERROR "The symlink was not replaced")
    endif()

    # The umask makes new files read-only
    file(MAKE_DIRECTORY ${WORK_DIR}/umask/group/dir)
    execute_process(
        COMMAND sh -c "umask 0222; exec \"$0\" \"$@\"" ${UNSHIELD} -d ${WORK_DIR}/umask x ${WORK_DIR}/cabinet/data1.cab
        RESULT_VARIABLE result
        OUTPUT_VARIABLE output
        ERROR_VARIABLE output
    )
    file(SHA256 ${DATA_DIR}/new.txt expected)
    file(GLOB_RECURSE names ${WORK_DIR}/umask/*.txt)
    list(LENGTH names count)
    if(NOT result EQUAL 0 OR NOT count EQUAL 1)
        message(SEND_ERROR "With umask 0222: exit code ${result}: ${output}")
    else()
        file(SHA256 ${names} actual)
        execute_process(COMMAND sh -c "test ! -w \"$0\" || test $(id -u) = 0" ${names} RESULT_VARIABLE result)
        if(NOT actual STREQUAL expected OR NOT result EQUAL 0)
            message(SEND_ERROR "Wrong content or permissions with umask 0222")
        endif()
    endif()
endif()
