cmake_minimum_required(VERSION 3.20)
project(my_libcpp VERSION 1.0.0 LANGUAGES CXX)

add_library(my_libcpp INTERFACE)
target_include_directories(my_libcpp INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(my_libcpp INTERFACE cxx_std_20)

if(CMAKE_PROJECT_NAME STREQUAL PROJECT_NAME)
    set(CMAKE_CXX_STANDARD 20)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)

    include(CTest)
    if(BUILD_TESTING)
        set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
        add_subdirectory(3rdparty/gtest)
        
        add_subdirectory(tests)
    endif()

    option(BUILD_SAMPLE "" ON)
    if(BUILD_SAMPLE)
        add_subdirectory(sample)
    endif()
endif()
