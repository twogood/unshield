# Extract and list cabinets with names in different encodings. See make_cabinet.c.
file(REMOVE_RECURSE ${WORK_DIR})
file(MAKE_DIRECTORY ${WORK_DIR})

function(run)
    execute_process(COMMAND ${ARGN}
        WORKING_DIRECTORY ${WORK_DIR}
        RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE errors ENCODING UTF-8)
    if(NOT result EQUAL 0)
        message(SEND_ERROR "${ARGN}: exit code ${result}\n${output}${errors}")
    endif()
    set(output "${output}" PARENT_SCOPE)
    set(errors "${errors}" PARENT_SCOPE)
endfunction()

# check(<cabinet> <options> <text in the messages> <path>...)
function(check cabinet options message)
    run(${MAKE_CABINET} ${cabinet})
    file(REMOVE_RECURSE ${WORK_DIR}/out)
    separate_arguments(options)
    run(${UNSHIELD} ${options} -d out x data1.cab)
    if((message STREQUAL "" AND errors MATCHES "Names are|Some names|Warning") OR NOT errors MATCHES "${message}")
        message(SEND_ERROR "${cabinet} ${options}: unexpected messages: ${errors}")
    endif()
    foreach(path IN LISTS ARGN)
        string(FIND "${output}" "  extracting: out/${path}\n" position)
        if(position EQUAL -1)
            message(SEND_ERROR "${cabinet} ${options}: ${path} is missing: ${output}")
        endif()
    endforeach()

    foreach(path IN LISTS ARGN)
        if(EXISTS "${WORK_DIR}/out/${path}")
            file(READ "${WORK_DIR}/out/${path}" text)
        else()
            set(text "missing")
        endif()
        if(NOT text STREQUAL "hello")
            message(SEND_ERROR "${cabinet} ${options}: ${path}: ${text}")
        endif()
    endforeach()
    file(GLOB_RECURSE files ${WORK_DIR}/out/*)
    list(LENGTH files count)
    list(LENGTH ARGN expected)
    if(NOT count EQUAL expected)
        message(SEND_ERROR "${cabinet} ${options}: expected ${expected} files, got ${files}")
    endif()
endfunction()

function(check_list text)
    run(${UNSHIELD} ${ARGN} data1.cab)
    string(FIND "${output}" "${text}" position)
    if(position EQUAL -1)
        message(SEND_ERROR "${ARGN}: ${text} is missing: ${output}")
    endif()
endfunction()

if(HAS_ENCODINGS)
    check(japanese "" "Names are read as CP932" "Program Files/dir/能力/タ.txt" "Program Files/dir/能力/ｱ.txt")
    check_list("Program Files\\dir\\能力\\タ.txt\n" l)
    check_list("testing: タ.txt\n" t)
    check(number "" "Names are read as CP932" "Program Files/タ.txt")
    foreach(encoding CP932 SHIFT_JIS) # a backslash is a yen sign in SHIFT_JIS
        check(mixed "-e ${encoding}" "" "Files/タ.txt" "Files/ダ.txt")
        check(japanese "-e ${encoding}" "" "Program Files/dir/能力/タ.txt" "Program Files/dir/能力/ｱ.txt")
    endforeach()

    check(western "" "Names are read as CP1252"
        "_Program_Files/sub dir._/[1]/Gruß.txt" "_Program_Files/sub dir._/[1]/€.txt"
        "_Program_Files/sub dir._/[1]/%81.txt" "_Program_Files/sub dir._/[1]/‚.txt"
        "_Program_Files/sub dir._/[1]/a_b_.txt" "_Program_Files/sub dir._/[1]/end._"
        "_Program_Files/sub dir._/[1]/tab%09.txt")
    check_list("<Program>Files\\sub dir. \\[1]\\a:b?.txt\n" l)
    check_list("<Program>Files\n" g)

    check(none "" "Names are read as CP1252" "Files/é.txt")
    check(none "-L" "Names are read as CP1252" "files/é.txt")
else()
    check(none "" "Use -e" "Files/%E9.txt")
endif()

# The encoding cannot be known, but the files get different names
check(mixed "" "Use -e" "Files/%83^.txt" "Files/%83_.txt")

if(NOT CMAKE_HOST_WIN32) # where these names are not possible
    check(same "-R" "" "My Files/step pavement/a?.txt"
        "My Files/step pavement/a*.txt" "My Files/step pavement/b.txt")
    if(HAS_ENCODINGS)
        check(same "-R -e CP1252" "" "My Files/step pavement/a?.txt"
            "My Files/step pavement/a*.txt" "My Files/step pavement/b.txt")
        check(none "-R -e CP1252" "" "Files/é.txt")
    endif()

    # A link leads out of the output directory
    function(check_link link)
        run(${MAKE_CABINET} same)
        file(REMOVE_RECURSE ${WORK_DIR}/outside ${WORK_DIR}/link)
        file(MAKE_DIRECTORY ${WORK_DIR}/outside/existing)
        cmake_path(GET link PARENT_PATH parent)
        file(MAKE_DIRECTORY "${WORK_DIR}/link/${parent}")
        file(CREATE_LINK ${WORK_DIR}/outside/${ARGV1} "${WORK_DIR}/link/${link}" SYMBOLIC)
        execute_process(COMMAND ${UNSHIELD} -d link x data1.cab
            WORKING_DIRECTORY ${WORK_DIR} RESULT_VARIABLE result OUTPUT_QUIET ERROR_VARIABLE errors)
        file(GLOB_RECURSE files LIST_DIRECTORIES TRUE ${WORK_DIR}/outside/*)
        if(result EQUAL 0 OR NOT files STREQUAL "${WORK_DIR}/outside/existing" OR NOT errors MATCHES "${ARGV2}")
            message(SEND_ERROR "Exit code ${result} for the link ${link}, outside has ${files}: ${errors}")
        endif()
    endfunction()
    check_link("My Files" "" "directory traversal")
    check_link("My Files/step pavement" existing "directory traversal")
    check_link("My Files" missing "Failed to create")

    # A link inside the output directory, and an output directory that is a link, are fine
    file(MAKE_DIRECTORY ${WORK_DIR}/inside/other)
    file(CREATE_LINK other "${WORK_DIR}/inside/My Files" SYMBOLIC)
    file(CREATE_LINK inside ${WORK_DIR}/output-link SYMBOLIC)
    run(${UNSHIELD} -d output-link x data1.cab)
    if(NOT EXISTS "${WORK_DIR}/inside/other/step pavement/b.txt")
        message(SEND_ERROR "Nothing was extracted through the links: ${output}${errors}")
    endif()
endif()

# Different names that become the same: the last file is kept, with a warning
run(${MAKE_CABINET} same)
run(${UNSHIELD} -d same x data1.cab)
if(NOT errors MATCHES "replaced: same/My Files/step pavement/a_.txt")
    message(SEND_ERROR "Expected a warning: ${errors}")
endif()

execute_process(COMMAND ${UNSHIELD} -e no-such-encoding l data1.cab
    WORKING_DIRECTORY ${WORK_DIR} RESULT_VARIABLE result OUTPUT_QUIET ERROR_VARIABLE errors)
if(result EQUAL 0 OR NOT errors MATCHES "Cannot use encoding")
    message(SEND_ERROR "Exit code ${result} for an unknown encoding: ${errors}")
endif()
