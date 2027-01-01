cmake_minimum_required(VERSION 3.25)

project(glbsketch
    VERSION 0.2.1
    DESCRIPTION "Draws a 3D scene (GLB) from a camera as a sketch: lines, shadow and a perspective grid"
    LANGUAGES C CXX)

option(GLBSKETCH_TESTS "Build the tests" ${PROJECT_IS_TOP_LEVEL})
option(GLBSKETCH_TOOL "Build the command-line tool" ${PROJECT_IS_TOP_LEVEL})
option(GLBSKETCH_WERROR "Warnings are errors" ${PROJECT_IS_TOP_LEVEL})

# Reads the GLB container and its JSON: one header, compiled into src/cgltf.c. It has no build of its own.
include(FetchContent)
FetchContent_Declare(cgltf
    URL      https://github.com/jkuhlmann/cgltf/archive/refs/tags/v1.15.zip
    URL_HASH SHA256=a2f5f6db978fd269a107e9284f4a7bac5d1132cd7cc5e6464e60c8aff81001d1
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(cgltf)

# Built from its sources by whoever uses it, so it is static and says nothing of installing.
add_library(glbsketch STATIC
    include/glbsketch/camera.hpp
    include/glbsketch/check.hpp
    include/glbsketch/drawing.hpp
    include/glbsketch/scene.hpp
    include/glbsketch/shot.hpp
    src/camera.cpp
    src/cgltf.c
    src/check.cpp
    src/drawing.cpp
    src/extras_writer.cpp
    src/glb_reader.cpp src/glb_reader.hpp
    src/inside.hpp
    src/json_values.cpp src/json_values.hpp
    src/line_finder.cpp src/line_finder.hpp
    src/ray_tree.cpp src/ray_tree.hpp
    src/rays.cpp src/rays.hpp
    src/scene.cpp src/scene_data.hpp
    src/shot_objects.cpp src/shot_objects.hpp
    src/starting_shot.cpp
    src/triangle.hpp
    src/vector_math.hpp)
add_library(glbsketch::glbsketch ALIAS glbsketch)
target_include_directories(glbsketch PUBLIC include)
target_include_directories(glbsketch SYSTEM PRIVATE "${cgltf_SOURCE_DIR}")
target_compile_features(glbsketch PUBLIC cxx_std_20)
find_package(Threads REQUIRED)
target_link_libraries(glbsketch PRIVATE Threads::Threads)
set_target_properties(glbsketch PROPERTIES POSITION_INDEPENDENT_CODE ON CXX_EXTENSIONS OFF)

# For our own code; cgltf is compiled as it comes.
add_library(glbsketch_warnings INTERFACE)
if(MSVC)
    target_compile_options(glbsketch_warnings INTERFACE
        $<$<COMPILE_LANGUAGE:CXX>:/W4 /utf-8 /permissive-> $<$<AND:$<COMPILE_LANGUAGE:CXX>,$<BOOL:${GLBSKETCH_WERROR}>>:/WX>)
    set_source_files_properties(src/cgltf.c PROPERTIES COMPILE_DEFINITIONS _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(glbsketch_warnings INTERFACE
        $<$<COMPILE_LANGUAGE:CXX>:-Wall -Wextra -Wpedantic -Wshadow -Wconversion>
        $<$<AND:$<COMPILE_LANGUAGE:CXX>,$<BOOL:${GLBSKETCH_WERROR}>>:-Werror>)
endif()
target_link_libraries(glbsketch PRIVATE $<BUILD_INTERFACE:glbsketch_warnings>)

if(GLBSKETCH_TOOL)
    add_executable(glbsketch-tool tools/glbsketch.cpp)
    set_target_properties(glbsketch-tool PROPERTIES OUTPUT_NAME glbsketch)
    target_link_libraries(glbsketch-tool PRIVATE glbsketch::glbsketch glbsketch_warnings)
endif()

if(GLBSKETCH_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
