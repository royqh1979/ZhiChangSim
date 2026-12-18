cmake_minimum_required(VERSION 3.16)

project(ZhiChangSim VERSION 0.9.0 LANGUAGES CXX)

set(QDS_VERSION_BUILD "")
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/.git")
    find_package(Git QUIET)
    if(GIT_FOUND)
        execute_process(
            COMMAND "${GIT_EXECUTABLE}" rev-list HEAD --count
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
            RESULT_VARIABLE QDS_GIT_VERSION_RESULT
            OUTPUT_VARIABLE QDS_GIT_VERSION_OUTPUT
            OUTPUT_STRIP_TRAILING_WHITESPACE
            ERROR_QUIET)
        if(QDS_GIT_VERSION_RESULT EQUAL 0)
            set(QDS_VERSION_BUILD "${QDS_GIT_VERSION_OUTPUT}")
        endif()
    endif()
endif()

if(QDS_VERSION_BUILD MATCHES "^[0-9]+$")
    set(QDS_APPLICATION_VERSION "${PROJECT_VERSION}.${QDS_VERSION_BUILD}")
    set(QDS_WINDOWS_VERSION_BUILD "${QDS_VERSION_BUILD}")
else()
    set(QDS_APPLICATION_VERSION "${PROJECT_VERSION}")
    set(QDS_WINDOWS_VERSION_BUILD 0)
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/.git/HEAD")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/.git/HEAD")
    file(READ "${CMAKE_CURRENT_SOURCE_DIR}/.git/HEAD" QDS_GIT_HEAD_CONTENT)
    string(STRIP "${QDS_GIT_HEAD_CONTENT}" QDS_GIT_HEAD_CONTENT)
    if(QDS_GIT_HEAD_CONTENT MATCHES "^ref: (.+)$"
            AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/.git/${CMAKE_MATCH_1}")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
            "${CMAKE_CURRENT_SOURCE_DIR}/.git/${CMAKE_MATCH_1}")
    endif()
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/.git/packed-refs")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
            "${CMAKE_CURRENT_SOURCE_DIR}/.git/packed-refs")
    endif()
endif()

option(QDS_ENABLE_XMILE_CORPUS_TESTS "Validate all SDXorg XMILE models during testing" OFF)
option(QDS_PROFILE_EXPERIMENT_TIMING "Instrument experiment matrix, run and summary phases" OFF)

configure_file(src/app/AppVersion.h.in src/app/AppVersion.h @ONLY)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    add_compile_options(/utf-8)
    add_compile_definitions(_SILENCE_STDEXT_ARR_ITERS_DEPRECATION_WARNING)
endif()

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(Qt5 5.12 REQUIRED COMPONENTS Widgets Svg Charts LinguistTools)

if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/3rdparty/eigen/Eigen/Core")
    message(FATAL_ERROR "Eigen submodule is missing; run git submodule update --init --recursive")
endif()
add_library(qds-eigen INTERFACE)
add_library(Eigen3::Eigen ALIAS qds-eigen)
target_include_directories(qds-eigen INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/3rdparty/eigen")

add_subdirectory(src/core)
add_subdirectory(src/io)
add_subdirectory(src/document)
add_subdirectory(src/render)
add_subdirectory(src/analysis)
add_subdirectory(src/ai)
add_subdirectory(src/app)
include(cmake/ZhiChangSimPackaging.cmake)

include(CTest)
if(BUILD_TESTING)
    add_custom_target(all-test-targets)
    add_custom_target(all-profile-targets)
    add_subdirectory(tests)
    add_subdirectory(examples)
endif()
