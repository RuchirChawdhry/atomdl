cmake_minimum_required(VERSION 3.25)
project(AtomDL VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_MFC_FLAG 1)

add_executable(AtomDL WIN32 src/app/AtomDL.cpp)
target_compile_definitions(AtomDL PRIVATE UNICODE _UNICODE)
target_compile_options(AtomDL PRIVATE /W4 /permissive- /utf-8)

include(CTest)
if(BUILD_TESTING)
    add_test(NAME mfc.startup COMMAND AtomDL --smoke-test)
    set_tests_properties(mfc.startup PROPERTIES TIMEOUT 15)
    add_subdirectory(tests)
endif()
