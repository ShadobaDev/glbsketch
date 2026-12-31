find_package(GTest CONFIG QUIET)
if(NOT GTest_FOUND)
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(GTest
        URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip
        URL_HASH SHA256=1f357c27ca988c3f7c6b4bf68a9395005ac6761f034046e9dde0896e3aba00e4
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
    FetchContent_MakeAvailable(GTest)
endif()

add_executable(glbsketch-tests glb_builder.hpp test_check.cpp test_drawing.cpp test_glb_reader.cpp test_line_finder.cpp test_ray_tree.cpp test_scene.cpp)
target_include_directories(glbsketch-tests PRIVATE "${PROJECT_SOURCE_DIR}/src") # what no program is shown: SceneData, RayTree
target_link_libraries(glbsketch-tests PRIVATE glbsketch::glbsketch glbsketch_warnings GTest::gtest_main)

include(GoogleTest)
gtest_discover_tests(glbsketch-tests DISCOVERY_MODE PRE_TEST)
