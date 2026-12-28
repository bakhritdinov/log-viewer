# Compiler warnings, formatting and static analysis for the project's own code
# (QtKeychain and generated code are left alone).
#
#   cmake --build <dir> --target format         clang-format the C++ sources in place
#   cmake --build <dir> --target format_check   fail on any unformatted C++ file
#   cmake --build <dir> --target tidy           clang-tidy over src/ (.clang-tidy)
#   cmake --build <dir> --target clazy          clazy, Qt's own checks, over src/
#   (tidy and clazy fail on any finding; run them after a build.)
#
# -DLOGVIEWER_WERROR=ON turns compiler warnings into errors (CI).

option(LOGVIEWER_WERROR "Treat compiler warnings in the project's code as errors" OFF)

# lv_target_warnings(<target>...): the warning set for the project's own targets.
function(lv_target_warnings)
    foreach(target ${ARGN})
        if(MSVC)
            target_compile_options(${target} PRIVATE /W4 /permissive-)
            if(LOGVIEWER_WERROR)
                target_compile_options(${target} PRIVATE /WX)
            endif()
        else()
            # Aggregates are initialised in part on purpose ({ kind, status }): the
            # rest keep their defaults.
            target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
            if(LOGVIEWER_WERROR)
                target_compile_options(${target} PRIVATE -Werror)
            endif()
        endif()
    endforeach()
endfunction()

file(GLOB_RECURSE _lv_cxx_sources CONFIGURE_DEPENDS
     ${PROJECT_SOURCE_DIR}/src/*.cpp ${PROJECT_SOURCE_DIR}/src/*.h
     ${PROJECT_SOURCE_DIR}/tests/*.cpp ${PROJECT_SOURCE_DIR}/tests/*.h)
file(GLOB_RECURSE _lv_cxx_units CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/src/*.cpp)

find_program(LOGVIEWER_CLANG_FORMAT NAMES clang-format)
if(LOGVIEWER_CLANG_FORMAT)
    add_custom_target(format
        COMMAND ${LOGVIEWER_CLANG_FORMAT} -i ${_lv_cxx_sources}
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        COMMENT "clang-format: formatting the C++ sources"
        VERBATIM)
    add_custom_target(format_check
        COMMAND ${LOGVIEWER_CLANG_FORMAT} --dry-run --Werror ${_lv_cxx_sources}
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        COMMENT "clang-format: checking the C++ sources"
        VERBATIM)
endif()

# Homebrew keeps LLVM's tools off the PATH; pipx puts clang-tidy in ~/.local/bin.
find_program(LOGVIEWER_CLANG_TIDY NAMES clang-tidy clang-tidy-18
             HINTS $ENV{HOME}/.local/bin /opt/homebrew/opt/llvm/bin /usr/local/opt/llvm/bin)
if(LOGVIEWER_CLANG_TIDY)
    add_custom_target(tidy
        COMMAND sh ${PROJECT_SOURCE_DIR}/tools/lint/tidy.sh ${CMAKE_BINARY_DIR} ${LOGVIEWER_CLANG_TIDY}
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        COMMENT "clang-tidy over src/"
        VERBATIM)
endif()

find_program(LOGVIEWER_CLAZY NAMES clazy-standalone HINTS /opt/homebrew/bin /usr/local/bin)
if(LOGVIEWER_CLAZY)
    add_custom_target(clazy
        COMMAND ${LOGVIEWER_CLAZY} -p ${CMAKE_BINARY_DIR}
                --checks=level1,no-non-pod-global-static --extra-arg=-Werror
                --header-filter=${PROJECT_SOURCE_DIR}/src/.* --ignore-dirs=${CMAKE_BINARY_DIR}
                ${_lv_cxx_units}
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        COMMENT "clazy (Qt checks) over src/"
        VERBATIM)
endif()
