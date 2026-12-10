cmake_minimum_required(VERSION 3.24)

project(GermanoRTXNative LANGUAGES CXX)

find_package(JNI REQUIRED)
find_package(Threads REQUIRED)

include(FetchContent)
FetchContent_Declare(
    vulkan_headers
    GIT_REPOSITORY https://github.com/KhronosGroup/Vulkan-Headers.git
    GIT_TAG v1.4.368
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(vulkan_headers)

add_library(germanort SHARED src/NativeRendererBridge.cpp)
target_compile_features(germanort PRIVATE cxx_std_20)
target_include_directories(germanort PRIVATE
    ${JNI_INCLUDE_DIRS}
    ${vulkan_headers_SOURCE_DIR}/include
)
target_link_libraries(germanort PRIVATE Threads::Threads ${CMAKE_DL_LIBS})

set_target_properties(germanort PROPERTIES
    OUTPUT_NAME "germanort"
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN YES
)

if(MSVC)
    target_compile_options(germanort PRIVATE /W4 /permissive-)
else()
    target_compile_options(germanort PRIVATE -Wall -Wextra -Wpedantic)
endif()
