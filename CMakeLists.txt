cmake_minimum_required(VERSION 3.20)
project(EverybodysTennisRecomp C RC)

set(CMAKE_C_STANDARD 11)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

file(GLOB RUNTIME_SRC runtime/*.c)
file(GLOB GENERATED_SRC generated/*.c)

add_executable(tennis ${RUNTIME_SRC} ${GENERATED_SRC} runtime/tennis.rc)
set_source_files_properties(runtime/tennis.rc PROPERTIES OBJECT_DEPENDS ${CMAKE_SOURCE_DIR}/installer/setup.ico)
file(GLOB FFMPEG_DIR LIST_DIRECTORIES true ${CMAKE_SOURCE_DIR}/tools/ffmpeg/ffmpeg-*)
target_include_directories(tennis PRIVATE runtime runtime/vk/include generated ${FFMPEG_DIR}/include)
target_compile_definitions(tennis PRIVATE _CRT_SECURE_NO_WARNINGS _USE_MATH_DEFINES WIN32_LEAN_AND_MEAN)
# generated code: keep optimisation moderate so the huge translation units compile quickly
target_compile_options(tennis PRIVATE "$<$<COMPILE_LANGUAGE:C>:-O2;-fno-strict-aliasing;-Wno-unused-label;-Wno-unused-variable;-Wno-unreachable-code;-Wno-parentheses-equality;-Wno-tautological-compare;-Wno-unused-but-set-variable>")
# renderer: line tables so --profile samples can be resolved to source lines
set_source_files_properties(runtime/render.c PROPERTIES COMPILE_OPTIONS "-gline-tables-only")
target_link_libraries(tennis PRIVATE user32 gdi32 winmm msimg32 d3d11 dxguid setupapi hid bcrypt gdiplus comdlg32)
set_target_properties(tennis PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/bin)
if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
  target_link_options(tennis PRIVATE -mwindows -Wl,--stack,16777216)  # -mwindows: no console window
endif()
