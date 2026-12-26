# A program that uses glbsketch as README.md says, but for where the sources come from: here they are this repository.
cmake_minimum_required(VERSION 3.25)
project(consumer LANGUAGES CXX)

include(FetchContent)
FetchContent_Declare(glbsketch SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../..")
FetchContent_MakeAvailable(glbsketch)

add_executable(consumer main.cpp)
target_link_libraries(consumer PRIVATE glbsketch::glbsketch)
