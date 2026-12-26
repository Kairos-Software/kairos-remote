cmake_minimum_required(VERSION 3.21)
project(KairosMotor VERSION 0.1.0 LANGUAGES CXX)

# Requisito del propietario: Windows 7 SP1+ (x86 y x64) y Android 7 (API 24). Ver DECISION-TECNOLOGIA.md.
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(KAIROS_BUILD_TESTS "Compilar pruebas del núcleo" ON)

add_library(kairos_core SHARED
    src/frame.cpp
    src/capture_gdi.cpp
)
target_include_directories(kairos_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_definitions(kairos_core
    PRIVATE KAIROS_BUILDING_DLL KAIROS_VERSION="${PROJECT_VERSION}"
    INTERFACE KAIROS_USING_DLL)
set_target_properties(kairos_core PROPERTIES CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)

if(MSVC)
    # VS 2022 (MSVC v143). Las herramientas de VS 2026 (14.50) ya no compilan para Windows 7.
    if(MSVC_VERSION GREATER_EQUAL 1950)
        message(FATAL_ERROR "Usar MSVC v143 (VS 2022): MSVC ${MSVC_VERSION} no admite Windows 7.")
    endif()
    # CRT estático: no depende del redistribuible ni de la UCRT del sistema.
    set_property(TARGET kairos_core PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    target_compile_definitions(kairos_core PUBLIC _WIN32_WINNT=0x0601 WINVER=0x0601 UNICODE _UNICODE)
    target_compile_options(kairos_core PRIVATE /W4 /WX /permissive- /sdl /utf-8 /guard:cf)
    target_link_options(kairos_core PRIVATE /guard:cf /DYNAMICBASE /NXCOMPAT)
    target_link_libraries(kairos_core PRIVATE user32 gdi32)
    if(CMAKE_SIZEOF_VOID_P EQUAL 4)
        target_link_options(kairos_core PRIVATE /SUBSYSTEM:WINDOWS,6.01 /SAFESEH)
    else()
        target_link_options(kairos_core PRIVATE /SUBSYSTEM:WINDOWS,6.01)
    endif()
else()
    target_compile_options(kairos_core PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()

if(KAIROS_BUILD_TESTS)
    enable_testing()
    add_executable(kairos_tests tests/test_main.cpp)
    target_link_libraries(kairos_tests PRIVATE kairos_core)
    target_compile_definitions(kairos_tests PRIVATE KAIROS_VERSION="${PROJECT_VERSION}")
    if(MSVC)
        set_property(TARGET kairos_tests PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
        target_compile_options(kairos_tests PRIVATE /W4 /WX /permissive- /utf-8)
        target_link_options(kairos_tests PRIVATE /SUBSYSTEM:CONSOLE,6.01)
        target_link_libraries(kairos_tests PRIVATE user32)
    endif()
    add_test(NAME nucleo COMMAND kairos_tests)
endif()
