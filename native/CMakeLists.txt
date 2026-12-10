cmake_minimum_required(VERSION 3.24)

project(GermanoRTXNative LANGUAGES CXX)

find_package(JNI REQUIRED)
find_package(Java REQUIRED COMPONENTS Development)
find_package(Threads REQUIRED)

# Generate the JNI contract from the Java declarations before compiling C++.
# Including this header makes Java/C++ signature drift a compile-time failure.
set(GERMANORT_JNI_HEADER_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated-jni")
set(GERMANORT_JNI_CLASSES_DIR "${CMAKE_CURRENT_BINARY_DIR}/jni-classes")
set(GERMANORT_JNI_HEADER "${GERMANORT_JNI_HEADER_DIR}/dev_vicgermano_germanort_nativebridge_NativeRendererBridge.h")
set(GERMANORT_JNI_JAVA "${CMAKE_CURRENT_SOURCE_DIR}/../src/client/java/dev/vicgermano/germanort/nativebridge/NativeRendererBridge.java")

add_custom_command(
    OUTPUT "${GERMANORT_JNI_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GERMANORT_JNI_HEADER_DIR}" "${GERMANORT_JNI_CLASSES_DIR}"
    COMMAND "${Java_JAVAC_EXECUTABLE}" -h "${GERMANORT_JNI_HEADER_DIR}" -d "${GERMANORT_JNI_CLASSES_DIR}" "${GERMANORT_JNI_JAVA}"
    DEPENDS "${GERMANORT_JNI_JAVA}"
    VERBATIM
)
add_custom_target(germanort_jni_contract DEPENDS "${GERMANORT_JNI_HEADER}")

include(FetchContent)
FetchContent_Declare(
    vulkan_headers
    GIT_REPOSITORY https://github.com/KhronosGroup/Vulkan-Headers.git
    GIT_TAG v1.4.368
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(vulkan_headers)

add_library(germanort SHARED src/NativeRendererBridge.cpp)
add_dependencies(germanort germanort_jni_contract)
target_compile_features(germanort PRIVATE cxx_std_20)
target_include_directories(germanort PRIVATE
    ${JNI_INCLUDE_DIRS}
    ${vulkan_headers_SOURCE_DIR}/include
    ${GERMANORT_JNI_HEADER_DIR}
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
