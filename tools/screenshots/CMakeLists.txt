set(CMAKE_MFC_FLAG 0)
add_executable(captureScreenshots captureScreenshots.cpp)
target_compile_options(captureScreenshots PRIVATE /W4 /permissive- /utf-8)
target_link_libraries(captureScreenshots PRIVATE user32 gdi32 gdiplus comctl32 AtomDLStorage AtomDLBits AtomDLAtoms ws2_32)
