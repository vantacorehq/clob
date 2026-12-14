cmake_minimum_required(VERSION 3.16)

project(vanta_clob VERSION 0.1.0 LANGUAGES CXX)

include(CTest)
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

add_library(clob src/clob.cpp)
add_library(clob::clob ALIAS clob)

target_compile_features(clob PUBLIC cxx_std_17)
target_include_directories(
    clob
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)

if(MSVC)
    target_compile_options(clob PRIVATE /W4 /WX)
else()
    target_compile_options(clob PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()

if(BUILD_TESTING)
    add_executable(clob_tests tests/test.cpp)
    target_link_libraries(clob_tests PRIVATE clob::clob)
    if(MSVC)
        target_compile_options(clob_tests PRIVATE /W4 /WX)
    else()
        target_compile_options(clob_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
    endif()
    add_test(NAME clob_tests COMMAND clob_tests)
endif()

option(CLOB_BUILD_BENCHMARKS "Build the deterministic matching benchmark" ON)
if(CLOB_BUILD_BENCHMARKS)
    add_executable(clob_bench bench/bench.cpp)
    target_link_libraries(clob_bench PRIVATE clob::clob)
    if(MSVC)
        target_compile_options(clob_bench PRIVATE /W4 /WX)
    else()
        target_compile_options(clob_bench PRIVATE -Wall -Wextra -Wpedantic -Werror)
    endif()
endif()

install(
    TARGETS clob
    EXPORT clobTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(
    EXPORT clobTargets
    FILE clobTargets.cmake
    NAMESPACE clob::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/clob
)

configure_package_config_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/clobConfig.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/clobConfig.cmake"
    INSTALL_DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/clob"
)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/clobConfigVersion.cmake"
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion
)
install(
    FILES
        "${CMAKE_CURRENT_BINARY_DIR}/clobConfig.cmake"
        "${CMAKE_CURRENT_BINARY_DIR}/clobConfigVersion.cmake"
    DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/clob"
)
