cmake_minimum_required(VERSION 3.27)
project(unshield VERSION 1.7.0 LANGUAGES C)

if(POLICY CMP0207)
    cmake_policy(SET CMP0207 OLD) # normalized paths (since 4.3)
endif()

set(CMAKE_C_STANDARD 23)

include(CheckIncludeFiles)
include(CheckSymbolExists)
include(CheckCSourceCompiles)
include(GNUInstallDirs)

check_include_files(dlfcn.h HAVE_DLFCN_H)
check_include_files(inttypes.h HAVE_INTTYPES_H)
check_include_files(memory.h HAVE_MEMORY_H)
check_include_files(stdbool.h HAVE_STDBOOL_H)
check_include_files(stdint.h HAVE_STDINT_H)
check_include_files(stdlib.h HAVE_STDLIB_H)
check_include_files(strings.h HAVE_STRINGS_H)
check_include_files(string.h HAVE_STRING_H)
check_include_files(sys/stat.h HAVE_SYS_STAT_H)
check_include_files(sys/types.h HAVE_SYS_TYPES_H)
check_include_files(unistd.h HAVE_UNISTD_H)
check_symbol_exists(fnmatch fnmatch.h HAVE_FNMATCH)
if(NOT WIN32) # which has its own functions for this
    find_package(Iconv)
    set(HAVE_ICONV ${Iconv_FOUND})
endif()

set(SIZE_FORMAT "zi")
check_c_source_compiles("#include <stdio.h>\nint main(void) { size_t value = 0; printf(\"%${SIZE_FORMAT}\", value); return 0; }" SIZE_FORMAT_ZI)
if(NOT SIZE_FORMAT_ZI)
    set(SIZE_FORMAT "i")
    check_c_source_compiles("#include <stdio.h>\nint main(void) { size_t value = 0; printf(\"%${SIZE_FORMAT}\", value); return 0; }" SIZE_FORMAT_I)
    if(NOT SIZE_FORMAT_I)
        set(SIZE_FORMAT "li")
        check_c_source_compiles("#include <stdio.h>\nint main(void) { size_t value = 0; printf(\"%${SIZE_FORMAT}\", value); return 0; }" SIZE_FORMAT_LI)
        if(NOT SIZE_FORMAT_LI)
            message(FATAL_ERROR "You must be using a really weird platform!")
        endif()
    endif()
endif()

if(MSVC)
    add_definitions(-D_CRT_SECURE_NO_WARNINGS)
    include_directories(${CMAKE_CURRENT_SOURCE_DIR}/win32_msvc)
endif()

option(BUILD_STATIC "Build static version of unshield and libunshield" OFF)
if(BUILD_STATIC)
    set(BUILD_SHARED_LIBS OFF)
    set(OPENSSL_USE_STATIC_LIBS ON)
    set(ZLIB_USE_STATIC_LIBS ON)
else()
    set(BUILD_SHARED_LIBS ON)
endif()

find_package(ZLIB REQUIRED)
find_package(OpenSSL COMPONENTS Crypto)

if(${OpenSSL_FOUND})
    option(USE_OUR_OWN_MD5 "Build using own md5 implementation" OFF)
else()
    option(USE_OUR_OWN_MD5 "Build using own md5 implementation" ON)
endif()

message(STATUS "OpenSSL_FOUND: ${OpenSSL_FOUND}")
message(STATUS "USE_OUR_OWN_MD5: ${USE_OUR_OWN_MD5}")
message(STATUS "BUILD_STATIC: ${BUILD_STATIC}")

set(UNSHIELD_RUNTIME_DEPENDENCY_ARGS)
if(WIN32)
    list(APPEND UNSHIELD_RUNTIME_DEPENDENCY_ARGS
        RUNTIME_DEPENDENCY_SET WIN_DLL_SET)
endif()

if(IS_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/test")
    include(CTest)
    message(STATUS "BUILD_TESTING: ${BUILD_TESTING}")
    if(BUILD_TESTING)
        add_subdirectory(test)
    endif()
else()
    set(BUILD_TESTING OFF)
endif()

add_definitions(-DHAVE_CONFIG_H)
configure_file(${CMAKE_CURRENT_SOURCE_DIR}/lib/unshield_config.h.in ${CMAKE_CURRENT_BINARY_DIR}/lib/unshield_config.h)
configure_file(${CMAKE_CURRENT_SOURCE_DIR}/libunshield.pc.in ${CMAKE_CURRENT_BINARY_DIR}/libunshield.pc @ONLY)
include_directories(${CMAKE_CURRENT_BINARY_DIR})
include_directories(${CMAKE_CURRENT_BINARY_DIR}/lib)

add_subdirectory(lib)
add_subdirectory(src)

install(FILES man/unshield.1 DESTINATION ${CMAKE_INSTALL_MANDIR}/man1)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/libunshield.pc DESTINATION ${CMAKE_INSTALL_LIBDIR}/pkgconfig)
install(EXPORT unshieldConfig NAMESPACE unshield:: DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/unshield)

if(WIN32)
    set(WIN_DLL_DIRS "$<TARGET_RUNTIME_DLL_DIRS:unshield>")
    if(BUILD_SHARED_LIBS)
        list(APPEND WIN_DLL_DIRS "$<TARGET_RUNTIME_DLL_DIRS:libunshield>")
    endif()

    if(MINGW)
        get_filename_component(MINGW_RUNTIME_DLL_DIR "${CMAKE_C_COMPILER}" DIRECTORY)
        list(APPEND WIN_DLL_DIRS "${MINGW_RUNTIME_DLL_DIR}")
    endif()

    install(RUNTIME_DEPENDENCY_SET WIN_DLL_SET
        DIRECTORIES
            ${WIN_DLL_DIRS}
        PRE_EXCLUDE_REGEXES
            "api-ms-.*"
            "ext-ms-.*"
            "wtdccm\\.dll"
        POST_EXCLUDE_REGEXES
            "[/\\\\][Ss]ystem32[/\\\\].*"
            "[/\\\\][Ss]ysWOW64[/\\\\].*"
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    )
endif()
