cmake_minimum_required(VERSION 3.25)
project(ComClient LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY MultiThreaded)
set(CMAKE_CXX_FLAGS "/nologo /EHsc")
set(CMAKE_CXX_FLAGS_RELEASE "/O2 /DNDEBUG")
set(CMAKE_EXE_LINKER_FLAGS_RELEASE "/INCREMENTAL:NO /OPT:REF /OPT:ICF")

file(GLOB SHARED_SOURCES CONFIGURE_DEPENDS src/shared/*.cpp)
file(GLOB LAUNCHER_SOURCES CONFIGURE_DEPENDS src/launcher/*.cpp)
file(GLOB INSTALLER_SOURCES CONFIGURE_DEPENDS src/installer/*.cpp)

function(com_options target)
    target_include_directories(${target} PRIVATE src ${CMAKE_SOURCE_DIR})
    target_compile_definitions(${target} PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0A00)
    target_compile_options(${target} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/W4 /WX /permissive- /utf-8 /fp:precise /guard:cf /Gy /Gw>)
endfunction()

add_library(com-shared STATIC ${SHARED_SOURCES})
com_options(com-shared)
target_precompile_headers(com-shared PRIVATE src/pch.h)

add_executable(Com WIN32 ${LAUNCHER_SOURCES} src/launcher/launcher.rc)
com_options(Com)
target_precompile_headers(Com REUSE_FROM com-shared)
target_link_libraries(Com PRIVATE com-shared advapi32 bcrypt comctl32 crypt32 d2d1 dnsapi dwmapi dwrite gdi32 ole32 shell32 user32 uxtheme winhttp ws2_32)
target_link_options(Com PRIVATE /MANIFEST:NO /GUARD:CF)
file(GLOB_RECURSE ASSETS CONFIGURE_DEPENDS assets/*.png assets/*.ico assets/fonts/Barlow/*.ttf)
set_property(SOURCE src/launcher/launcher.rc PROPERTY OBJECT_DEPENDS
    ${CMAKE_SOURCE_DIR}/src/launcher/launcher.manifest ${ASSETS})

set(PAYLOAD ${CMAKE_BINARY_DIR}/Com.exe.cmd1)
add_custom_command(
    OUTPUT ${PAYLOAD}
    COMMAND powershell -NoProfile -ExecutionPolicy Bypass -File ${CMAKE_SOURCE_DIR}/tools/pack.ps1 $<TARGET_FILE:Com> ${PAYLOAD}
    DEPENDS Com tools/pack.ps1
    VERBATIM)

add_executable(Com-Installer WIN32 ${INSTALLER_SOURCES} src/installer/installer.rc ${PAYLOAD})
com_options(Com-Installer)
target_include_directories(Com-Installer PRIVATE ${CMAKE_BINARY_DIR})
target_precompile_headers(Com-Installer REUSE_FROM com-shared)
target_link_libraries(Com-Installer PRIVATE com-shared advapi32 comctl32 dwmapi gdi32 ole32 shell32 user32 uxtheme winhttp)
target_link_options(Com-Installer PRIVATE /MANIFEST:NO /GUARD:CF)
set_property(SOURCE src/installer/installer.rc PROPERTY OBJECT_DEPENDS
    ${PAYLOAD} ${CMAKE_SOURCE_DIR}/src/installer/installer.manifest ${ASSETS})