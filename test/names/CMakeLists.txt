add_executable(make_names_cabinet make_cabinet.c)
if(HAVE_ICONV OR WIN32)
    set(HAS_ENCODINGS TRUE)
endif()
include(CheckSymbolExists)
check_symbol_exists(__GLIBC__ "features.h" HAS_GLIBC)
add_test(
    NAME names
    COMMAND ${CMAKE_COMMAND}
        -DUNSHIELD=$<TARGET_FILE:unshield>
        -DMAKE_CABINET=$<TARGET_FILE:make_names_cabinet>
        -DHAS_ENCODINGS=${HAS_ENCODINGS}
        -DHAS_GLIBC=${HAS_GLIBC}
        -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/work
        -P ${CMAKE_CURRENT_SOURCE_DIR}/names.cmake
)
set_property(TEST names PROPERTY ENVIRONMENT "LC_ALL=C") # the result does not depend on the locale
set_property(TEST names PROPERTY ENVIRONMENT_MODIFICATION PATH=path_list_append:$<TARGET_RUNTIME_DLL_DIRS:unshield>)
