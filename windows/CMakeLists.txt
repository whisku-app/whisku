cmake_minimum_required(VERSION 3.20)
project(Whisku LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(Whisku WIN32
    src/main.cpp
    app.rc
    app.manifest
)

target_compile_definitions(Whisku PRIVATE UNICODE _UNICODE NOMINMAX)
if(MSVC)
    target_compile_options(Whisku PRIVATE /O2 /utf-8 /EHsc /W3 /MT)
else()
    target_compile_options(Whisku PRIVATE -O2 -municode)
endif()

target_link_libraries(Whisku PRIVATE user32 gdi32 gdiplus d3d11 shell32 advapi32 winhttp wtsapi32 bcrypt ole32 oleaut32 uuid comctl32)
