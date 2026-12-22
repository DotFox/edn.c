# EDN.C - CMake build configuration
# Cross-platform build support for Unix, macOS, and Windows
cmake_minimum_required(VERSION 3.10)

# Library version: <Clojure major>.<Clojure minor>.<edn.c release>, read from the
# EDN_VERSION_* macros in include/edn.h, which are the single source for it.
file(STRINGS "${CMAKE_CURRENT_LIST_DIR}/include/edn.h" EDN_VERSION_DEFINES
     REGEX "^#define EDN_VERSION_(MAJOR|MINOR|PATCH) +[0-9]+")
foreach(part MAJOR MINOR PATCH)
    string(REGEX MATCH "EDN_VERSION_${part} +([0-9]+)" _ "${EDN_VERSION_DEFINES}")
    set(EDN_VERSION_${part} "${CMAKE_MATCH_1}")
endforeach()
if(EDN_VERSION_MAJOR STREQUAL "" OR EDN_VERSION_MINOR STREQUAL "" OR EDN_VERSION_PATCH STREQUAL "")
    message(FATAL_ERROR "Could not read EDN_VERSION_* from include/edn.h")
endif()

project(edn VERSION ${EDN_VERSION_MAJOR}.${EDN_VERSION_MINOR}.${EDN_VERSION_PATCH} LANGUAGES C)

# C11 standard
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# Optional features (disabled by default)
option(EDN_ENABLE_CLOJURE_EXTENSION "Enable Clojure extensions (ratio, extended integers, metadata, map namespace syntax, extended characters)" OFF)
option(EDN_ENABLE_EXPERIMENTAL_EXTENSION "Enable experimental features (text blocks, underscores in numeric literals)" OFF)
option(EDN_ENABLE_DEBUG "Enable debug build with sanitizers" OFF)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

set(EDN_FEATURES "")
foreach(feature EDN_ENABLE_CLOJURE_EXTENSION EDN_ENABLE_EXPERIMENTAL_EXTENSION)
    if(${feature})
        list(APPEND EDN_FEATURES ${feature})
    endif()
endforeach()

# Compiler flags
if(MSVC)
    # MSVC compiler flags
    add_compile_options(/W4)
    # Debug vs Release
    if(EDN_ENABLE_DEBUG)
        add_compile_options(/Od /Zi)
        add_compile_definitions(DEBUG)
        # AddressSanitizer support for MSVC
        add_compile_options(/fsanitize=address)
        # Disable runtime checks that conflict with ASAN
        string(REPLACE "/RTC1" "" CMAKE_C_FLAGS_DEBUG "${CMAKE_C_FLAGS_DEBUG}")
    else()
        add_compile_options(/O2)
        add_compile_definitions(NDEBUG)
    endif()
else()
    # GCC/Clang flags
    add_compile_options(-Wall -Wextra -Wpedantic)
    # Hidden default visibility — public API is exported via EDN_API only.
    # Reduces ABI surface for shared library consumers and protects against
    # accidental leakage of internal symbols.
    add_compile_options(-fvisibility=hidden)
    # Debug vs Release
    if(EDN_ENABLE_DEBUG)
        add_compile_options(-g -O0)
        add_compile_definitions(DEBUG)
        # Sanitizers for debug build
        add_compile_options(-fsanitize=address,leak,undefined)
        add_link_options(-fsanitize=address,leak,undefined)
    else()
        add_compile_options(-O2)
        add_compile_definitions(NDEBUG)
    endif()
endif()

# Source files
set(SOURCES
    src/edn.c
    src/diagnostics.c
    src/arena.c
    src/simd.c
    src/string.c
    src/number.c
    src/character.c
    src/identifier.c
    src/symbolic.c
    src/equality.c
    src/uniqueness.c
    src/collection.c
    src/tagged.c
    src/discard.c
    src/reader.c
    src/stream.c
    src/metadata.c
    src/newline_finder.c
    src/writer.c
    src/ryu/d2s.c
)

# Library target. Default is STATIC; pass -DEDN_BUILD_SHARED=ON for a shared library.
option(EDN_BUILD_SHARED "Build edn as a shared library (default: STATIC)" OFF)
if(EDN_BUILD_SHARED)
    add_library(edn SHARED ${SOURCES})
    target_compile_definitions(edn PRIVATE EDN_BUILDING_SHARED)
    target_compile_definitions(edn INTERFACE EDN_USING_SHARED)
    set_target_properties(edn PROPERTIES C_VISIBILITY_PRESET hidden)
else()
    add_library(edn STATIC ${SOURCES})
endif()

add_library(edn::edn ALIAS edn)
target_include_directories(edn
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    PRIVATE src)
target_compile_definitions(edn PUBLIC ${EDN_FEATURES})

# Platform-specific libraries
set(EDN_SYSTEM_LIBS "")
if(UNIX AND NOT APPLE)
    list(APPEND EDN_SYSTEM_LIBS m)
endif()

# Thread support for the global external-type registry mutex.
if(UNIX)
    set(THREADS_PREFER_PTHREAD_FLAG ON)
    find_package(Threads REQUIRED)
    list(APPEND EDN_SYSTEM_LIBS Threads::Threads)
endif()
target_link_libraries(edn PUBLIC ${EDN_SYSTEM_LIBS})

# Embedded builds need only the library. Some tests use private symbols.
set(EDN_BUILD_TOOLS_DEFAULT OFF)
if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR AND NOT EDN_BUILD_SHARED)
    set(EDN_BUILD_TOOLS_DEFAULT ON)
endif()
option(EDN_BUILD_TESTS "Build tests" ${EDN_BUILD_TOOLS_DEFAULT})
if(EDN_BUILD_TESTS)
    enable_testing()
    configure_file(test/data/config.edn test/data/config.edn COPYONLY)
    file(GLOB TEST_SOURCES "test/*.c")
    foreach(TEST_SOURCE ${TEST_SOURCES})
        get_filename_component(TEST_NAME ${TEST_SOURCE} NAME_WE)
        add_executable(${TEST_NAME} ${TEST_SOURCE})
        target_link_libraries(${TEST_NAME} edn)
        add_test(NAME ${TEST_NAME} COMMAND ${TEST_NAME})
    endforeach()
endif()

option(EDN_BUILD_BENCHMARKS "Build benchmarks" ${EDN_BUILD_TOOLS_DEFAULT})
if(EDN_BUILD_BENCHMARKS)
    file(GLOB BENCH_SOURCES "bench/*.c")
    foreach(BENCH_SOURCE ${BENCH_SOURCES})
        get_filename_component(BENCH_NAME ${BENCH_SOURCE} NAME_WE)
        add_executable(${BENCH_NAME} ${BENCH_SOURCE})
        if(BENCH_NAME STREQUAL "bench_memory")
            target_sources(bench_memory PRIVATE ${SOURCES})
            target_include_directories(bench_memory PRIVATE include src)
            target_compile_definitions(bench_memory PRIVATE ${EDN_FEATURES})
            target_link_libraries(bench_memory PRIVATE ${EDN_SYSTEM_LIBS})
            if(MSVC)
                target_compile_options(bench_memory PRIVATE "/FI${CMAKE_CURRENT_SOURCE_DIR}/bench/bench_alloc.h")
            else()
                target_compile_options(bench_memory PRIVATE -include "${CMAKE_CURRENT_SOURCE_DIR}/bench/bench_alloc.h")
            endif()
        else()
            target_link_libraries(${BENCH_NAME} edn)
        endif()
        if(MSVC)
            target_compile_options(${BENCH_NAME} PRIVATE /O2)
        else()
            target_compile_options(${BENCH_NAME} PRIVATE -O3)
        endif()
        target_compile_definitions(${BENCH_NAME} PRIVATE _POSIX_C_SOURCE=200809L)
    endforeach()
endif()

option(EDN_BUILD_EXAMPLES "Build examples" ${EDN_BUILD_TOOLS_DEFAULT})
if(EDN_BUILD_EXAMPLES)
    file(GLOB EXAMPLE_SOURCES "examples/*.c")
    if(WIN32)
        list(FILTER EXAMPLE_SOURCES EXCLUDE REGEX "edn_cli\\.c$")
        list(FILTER EXAMPLE_SOURCES EXCLUDE REGEX "edn_tui\\.c$")
    endif()
    foreach(EXAMPLE_SOURCE ${EXAMPLE_SOURCES})
        get_filename_component(EXAMPLE_NAME ${EXAMPLE_SOURCE} NAME_WE)
        add_executable(${EXAMPLE_NAME} ${EXAMPLE_SOURCE})
        target_link_libraries(${EXAMPLE_NAME} edn)
    endforeach()
endif()

# libFuzzer harness (clang only; requires -fsanitize=fuzzer)
option(EDN_BUILD_FUZZER "Build libFuzzer harness (requires clang + -fsanitize=fuzzer)" OFF)
if(EDN_BUILD_FUZZER)
    if(NOT CMAKE_C_COMPILER_ID MATCHES "Clang")
        message(FATAL_ERROR "EDN_BUILD_FUZZER requires Clang for -fsanitize=fuzzer")
    endif()
    add_executable(edn_fuzz fuzz/fuzz_edn.c ${SOURCES})
    target_compile_options(edn_fuzz PRIVATE -g -O1 -fsanitize=fuzzer,address,undefined)
    target_link_options(edn_fuzz PRIVATE -fsanitize=fuzzer,address,undefined)
    target_compile_definitions(edn_fuzz PRIVATE ${EDN_FEATURES})
    target_include_directories(edn_fuzz PRIVATE include src)
endif()

# Install targets
set(EDN_CONFIG_DIR "${CMAKE_INSTALL_LIBDIR}/cmake/edn")
install(TARGETS edn EXPORT ednTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES include/edn.h DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(EXPORT ednTargets NAMESPACE edn:: DESTINATION ${EDN_CONFIG_DIR})
configure_package_config_file(cmake/ednConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/ednConfig.cmake"
    INSTALL_DESTINATION ${EDN_CONFIG_DIR})
write_basic_package_version_file("${CMAKE_CURRENT_BINARY_DIR}/ednConfigVersion.cmake"
    VERSION ${PROJECT_VERSION} COMPATIBILITY SameMajorVersion)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/ednConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/ednConfigVersion.cmake"
    DESTINATION ${EDN_CONFIG_DIR})

# Print configuration
message(STATUS "EDN.C ${PROJECT_VERSION} Build Configuration:")
message(STATUS "  System: ${CMAKE_SYSTEM_NAME}")
message(STATUS "  Processor: ${CMAKE_SYSTEM_PROCESSOR}")
message(STATUS "  Compiler: ${CMAKE_C_COMPILER_ID}")
message(STATUS "  Debug mode: ${EDN_ENABLE_DEBUG}")
message(STATUS "")
message(STATUS "Optional features:")
message(STATUS "  CLOJURE_EXTENSION:        ${EDN_ENABLE_CLOJURE_EXTENSION}")
message(STATUS "  EXPERIMENTAL_EXTENSION:   ${EDN_ENABLE_EXPERIMENTAL_EXTENSION}")
