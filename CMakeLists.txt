cmake_minimum_required(VERSION 3.20)
project(LensTL LANGUAGES CXX)

if(NOT MSVC)
    message(FATAL_ERROR "This project needs MSVC (Visual Studio 2019/2022) because it uses C++/WinRT.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Statically link the MSVC runtime so LensTL.exe / LensTL_Launcher.exe run on PCs that don't have
# the Visual C++ redistributable (or Visual Studio) installed.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_executable(LensTL WIN32
    src/main.cpp
    src/config.cpp
    src/capture.cpp
    src/ocr.cpp
    src/grouping.cpp
    src/translator.cpp
    src/overlay.cpp
    src/pipeline.cpp
    resources/app.rc
)

target_compile_definitions(LensTL PRIVATE UNICODE _UNICODE NOMINMAX)
target_compile_options(LensTL PRIVATE /W3 /utf-8 /permissive- /EHsc)
target_link_libraries(LensTL PRIVATE windowsapp user32 gdi32 shell32 dwmapi)

# Small Launcher window + tray icon that starts/stops the helper and LensTL
add_executable(LensTL_Launcher WIN32
    launcher/launcher.cpp
    resources/app.rc
)
target_compile_definitions(LensTL_Launcher PRIVATE UNICODE _UNICODE NOMINMAX)
target_compile_options(LensTL_Launcher PRIVATE /W3 /utf-8 /permissive- /EHsc)
target_link_libraries(LensTL_Launcher PRIVATE user32 gdi32 comctl32 shell32 dwmapi)

# Copy the example config next to the exe
add_custom_command(TARGET LensTL POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${CMAKE_SOURCE_DIR}/config.example.ini
            $<TARGET_FILE_DIR:LensTL>/config.example.ini)

# Offline helper + launcher next to the exe
add_custom_command(TARGET LensTL POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_SOURCE_DIR}/helper $<TARGET_FILE_DIR:LensTL>/helper
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${CMAKE_SOURCE_DIR}/run_lensTL.bat $<TARGET_FILE_DIR:LensTL>/run_lensTL.bat
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${CMAKE_SOURCE_DIR}/installer/install_lensTl.ps1 $<TARGET_FILE_DIR:LensTL>/install_lensTl.ps1
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${CMAKE_SOURCE_DIR}/installer/Setup.bat $<TARGET_FILE_DIR:LensTL>/Setup.bat)
