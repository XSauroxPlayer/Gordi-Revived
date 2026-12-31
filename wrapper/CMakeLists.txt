cmake_minimum_required(VERSION 3.24)
project(gordi_revived C)
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
  message(FATAL_ERROR "The game is 32-bit: configure with -A Win32")
endif()
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Shaders of present.c, compiled at build time (no d3dcompiler_47.dll needed when playing)
file(GLOB FXC_CANDIDATES "$ENV{ProgramFiles\(x86\)}/Windows Kits/10/bin/10.*/x64/fxc.exe")
list(SORT FXC_CANDIDATES COMPARE NATURAL ORDER DESCENDING)
if(NOT FXC_CANDIDATES)
  message(FATAL_ERROR "fxc.exe not found: install the Windows 10/11 SDK")
endif()
list(GET FXC_CANDIDATES 0 FXC)
set(SHADER_DIR ${CMAKE_BINARY_DIR}/shaders)
foreach(stage vs ps)
  add_custom_command(OUTPUT ${SHADER_DIR}/present_${stage}.h
    COMMAND ${CMAKE_COMMAND} -E make_directory ${SHADER_DIR}
    COMMAND ${FXC} /nologo /T ${stage}_4_0 /E ${stage} /O3 /Vn present_${stage} /Fh ${SHADER_DIR}/present_${stage}.h
            ${CMAKE_CURRENT_SOURCE_DIR}/src/present.hlsl
    DEPENDS src/present.hlsl VERBATIM)
endforeach()

# Our WING32.DLL: goes next to Math.exe in place of Microsoft's WinG.
add_library(WING32 SHARED src/main.c src/wing.c src/window.c src/film.c src/present.c src/test.c src/watchdog.c src/log.c
            src/WING32.def ${SHADER_DIR}/present_vs.h ${SHADER_DIR}/present_ps.h)
set_target_properties(WING32 PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/out
                      ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
target_include_directories(WING32 PRIVATE ${SHADER_DIR})
target_compile_definitions(WING32 PRIVATE WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS _WIN32_WINNT=0x0A00)
target_compile_options(WING32 PRIVATE /W3 /utf-8)
target_link_libraries(WING32 PRIVATE winmm d3d11 dxgi dxguid ole32 dwmapi psapi)
