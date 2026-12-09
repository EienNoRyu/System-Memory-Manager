cmake_minimum_required(VERSION 3.20)
project(SystemMemoryManager VERSION 9.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(SystemMemoryManager WIN32
    src/main_gui.cpp
    src/ntapi_cleaner.cpp
    src/authority.cpp
    src/config.cpp
    src/telemetry_hw.cpp
    res/app.rc
)

target_compile_definitions(SystemMemoryManager PRIVATE UNICODE _UNICODE _WIN32_WINNT=0x0A00)
target_link_libraries(SystemMemoryManager PRIVATE comctl32 gdi32 user32 shell32 advapi32 psapi uxtheme dxgi iphlpapi msimg32 gdiplus pdh ole32 dwmapi version)

if(MINGW)
    target_link_options(SystemMemoryManager PRIVATE -municode -mwindows -static -static-libgcc -static-libstdc++)
elseif(MSVC)
    set_property(TARGET SystemMemoryManager PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
