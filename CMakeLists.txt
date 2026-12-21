cmake_minimum_required(VERSION 3.20)
project(lir LANGUAGES CXX)

set(cpm_version 0.42.0)
set(cpm_file "${CMAKE_CURRENT_BINARY_DIR}/cmake/CPM-${cpm_version}.cmake")
if(NOT EXISTS "${cpm_file}")
    file(DOWNLOAD
        "https://github.com/cpm-cmake/CPM.cmake/releases/download/v${cpm_version}/CPM.cmake"
        "${cpm_file}.tmp"
        TLS_VERIFY ON
        STATUS cpm_download_status
    )
    list(GET cpm_download_status 0 cpm_download_code)
    if(NOT cpm_download_code EQUAL 0)
        file(REMOVE "${cpm_file}.tmp")
        list(GET cpm_download_status 1 cpm_download_error)
        message(FATAL_ERROR "Could not download CPM.cmake: ${cpm_download_error}")
    endif()
    file(RENAME "${cpm_file}.tmp" "${cpm_file}")
endif()
include("${cpm_file}")

set(BOOST_INCLUDE_LIBRARIES intrusive pool)
CPMAddPackage(
    NAME Boost
    VERSION 1.92.0
    URL https://github.com/boostorg/boost/releases/download/boost-1.92.0/boost-1.92.0-cmake.tar.xz
    URL_HASH SHA256=9bed76128d4e46755dbe818487788c6fceb6f72b378f4daa49b7e1e600d9088d
)

find_package(Ruby REQUIRED)
file(GLOB isa_descriptions CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/targets/*.rb")
set(isa_description_list "${CMAKE_CURRENT_BINARY_DIR}/isa-descriptions.txt")
file(GENERATE OUTPUT "${isa_description_list}" CONTENT "${isa_descriptions}\n")
set(isa_header "${CMAKE_CURRENT_BINARY_DIR}/generated/lir/targets.hpp")
set(isa_target_headers "${CMAKE_CURRENT_BINARY_DIR}/generated/lir/targets/architecture_ids.hpp")
foreach(description IN LISTS isa_descriptions)
    get_filename_component(target_name "${description}" NAME_WE)
    string(TOLOWER "${target_name}" target_name)
    list(APPEND isa_target_headers "${CMAKE_CURRENT_BINARY_DIR}/generated/lir/targets/${target_name}.hpp")
endforeach()
add_custom_command(
    OUTPUT "${isa_header}" ${isa_target_headers}
    COMMAND "${Ruby_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate_isa.rb" "${isa_header}"
    DEPENDS tools/generate_isa.rb isa_dsl.rb ${isa_descriptions} "${isa_description_list}"
    VERBATIM
)
add_custom_target(lir_targets DEPENDS "${isa_header}" ${isa_target_headers})

add_library(lir INTERFACE)
target_compile_features(lir INTERFACE cxx_std_20)
target_include_directories(lir INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(lir INTERFACE Boost::intrusive Boost::pool)

add_library(lir_isa INTERFACE)
add_dependencies(lir_isa lir_targets)
target_link_libraries(lir_isa INTERFACE lir)
target_include_directories(lir_isa INTERFACE "${CMAKE_CURRENT_BINARY_DIR}/generated")

add_executable(lir_demo examples/demo.cpp)
target_link_libraries(lir_demo PRIVATE lir_isa)

include(CTest)
if(BUILD_TESTING)
    CPMAddPackage(
        NAME googletest
        VERSION 1.18.0
        GITHUB_REPOSITORY google/googletest
        GIT_TAG v1.18.0
        OPTIONS "BUILD_GMOCK OFF" "INSTALL_GTEST OFF"
    )
    include(GoogleTest)
    add_executable(lir_tests
        tests/lir_test.cpp
        tests/instruction_storage_test.cpp
        tests/liveness_test.cpp
        tests/assembly_printer_test.cpp
    )
    target_link_libraries(lir_tests PRIVATE lir_isa GTest::gtest_main)
    gtest_discover_tests(lir_tests)
endif()
