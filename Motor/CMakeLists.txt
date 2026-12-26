cmake_minimum_required(VERSION 3.25)
project(KairosMotor VERSION 0.1.0 LANGUAGES C CXX)

# Requisito del propietario: Windows 7 SP1+ (x86 y x64) y Android 7 (API 24). Ver DECISION-TECNOLOGIA.md.
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(KAIROS_BUILD_TESTS "Compilar pruebas del núcleo" ON)

# CRT estático en todo el árbol, incluidas las dependencias.
set(CMAKE_POLICY_DEFAULT_CMP0091 NEW)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
if(WIN32)
    # Mínimo Windows 7 también para las dependencias: el SDK no expone APIs posteriores.
    add_compile_definitions(_WIN32_WINNT=0x0601 WINVER=0x0601)
endif()

# ---- Dependencias con versión y hash fijados (ver DEPENDENCIAS.md) ----------
include(FetchContent)
set(ENABLE_PROGRAMS OFF CACHE BOOL "" FORCE)
set(ENABLE_TESTING OFF CACHE BOOL "" FORCE)
set(MBEDTLS_FATAL_WARNINGS OFF CACHE BOOL "" FORCE)
set(USE_STATIC_MBEDTLS_LIBRARY ON CACHE BOOL "" FORCE)
set(USE_SHARED_MBEDTLS_LIBRARY OFF CACHE BOOL "" FORCE)
set(MSVC_STATIC_RUNTIME ON CACHE BOOL "" FORCE)
FetchContent_Declare(mbedtls
    URL https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-4.1.2/mbedtls-4.1.2.tar.bz2
    URL_HASH SHA256=392215e5e4846df04e2f4c4516079303bd73edde837d8f3e68fb4d4d7ddf0126
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SYSTEM)
FetchContent_MakeAvailable(mbedtls)

# nanopb 0.4.9.3: se usan su biblioteca de ejecución (C) y su generador; no su CMake.
FetchContent_Declare(nanopb
    URL https://github.com/nanopb/nanopb/releases/download/nanopb-0.4.9.3/nanopb-0.4.9.3.tar.gz
    URL_HASH SHA256=3dcfe9e47b7ae5f5e567ca8df7a5d1c8e43996898ad20c7ef9f61c4054b2d250
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SOURCE_SUBDIR sin-cmake)
FetchContent_MakeAvailable(nanopb)

# Python con protobuf 7.37.0 y grpcio-tools 1.86.0 (ver DEPENDENCIAS.md).
set(KAIROS_NANOPB_PYTHON "$ENV{LOCALAPPDATA}/KairosRemote/herramientas/nanopb-venv/Scripts/python.exe"
    CACHE FILEPATH "Python con protobuf y grpcio-tools para el generador de nanopb")
if(NOT EXISTS "${KAIROS_NANOPB_PYTHON}")
    message(FATAL_ERROR "Falta el Python del generador de nanopb: ${KAIROS_NANOPB_PYTHON}")
endif()
set(_kairos_gen "${CMAKE_CURRENT_BINARY_DIR}/generado")
file(MAKE_DIRECTORY "${_kairos_gen}")
add_custom_command(
    OUTPUT "${_kairos_gen}/kairos.pb.c" "${_kairos_gen}/kairos.pb.h"
    COMMAND "${KAIROS_NANOPB_PYTHON}" "${nanopb_SOURCE_DIR}/generator/nanopb_generator.py" -q
            -I "${CMAKE_CURRENT_SOURCE_DIR}/proto" -D "${_kairos_gen}" "${CMAKE_CURRENT_SOURCE_DIR}/proto/kairos.proto"
    DEPENDS proto/kairos.proto proto/kairos.options
    COMMENT "Generando mensajes Kairos con nanopb")
add_library(kairos_pb STATIC
    "${nanopb_SOURCE_DIR}/pb_common.c"
    "${nanopb_SOURCE_DIR}/pb_encode.c"
    "${nanopb_SOURCE_DIR}/pb_decode.c"
    "${_kairos_gen}/kairos.pb.c")
target_include_directories(kairos_pb SYSTEM PUBLIC "${nanopb_SOURCE_DIR}" "${_kairos_gen}")
set_target_properties(kairos_pb PROPERTIES POSITION_INDEPENDENT_CODE ON)

# libvpx 1.17.0 precompilada por Herramientas/compilar-libvpx.sh (su configure no usa CMake).
if(CMAKE_SIZEOF_VOID_P EQUAL 8)
    set(_kairos_arq x64)
else()
    set(_kairos_arq x86)
endif()
set(KAIROS_LIBVPX_DIR "${CMAKE_CURRENT_SOURCE_DIR}/build/deps/libvpx/${_kairos_arq}" CACHE PATH "libvpx compilada")
if(NOT EXISTS "${KAIROS_LIBVPX_DIR}/lib/vpx.lib" AND WIN32)
    message(FATAL_ERROR "Falta libvpx en ${KAIROS_LIBVPX_DIR}. Ejecutar desde Git Bash: "
                        "bash Herramientas/compilar-libvpx.sh ${_kairos_arq}")
endif()
add_library(kairos_vpx STATIC IMPORTED)
set_target_properties(kairos_vpx PROPERTIES IMPORTED_LOCATION "${KAIROS_LIBVPX_DIR}/lib/vpx.lib")
target_include_directories(kairos_vpx SYSTEM INTERFACE "${KAIROS_LIBVPX_DIR}/include")

add_library(kairos_core SHARED
    src/frame.cpp
    src/capture_gdi.cpp
    src/tls.cpp
    src/video_vp8.cpp
    src/messages.cpp
)
target_include_directories(kairos_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(kairos_core PRIVATE mbedtls kairos_vpx kairos_pb)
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

    add_executable(kairos_tls_tests tests/test_tls.cpp)
    target_link_libraries(kairos_tls_tests PRIVATE kairos_core mbedtls)
    if(MSVC)
        target_compile_options(kairos_tls_tests PRIVATE /W4 /WX /permissive- /utf-8)
        target_link_options(kairos_tls_tests PRIVATE /SUBSYSTEM:CONSOLE,6.01)
    endif()
    add_test(NAME tls COMMAND kairos_tls_tests)

    add_executable(kairos_video_tests tests/test_video.cpp)
    target_link_libraries(kairos_video_tests PRIVATE kairos_core)
    if(MSVC)
        target_compile_options(kairos_video_tests PRIVATE /W4 /WX /permissive- /utf-8)
        target_link_options(kairos_video_tests PRIVATE /SUBSYSTEM:CONSOLE,6.01)
        target_link_libraries(kairos_video_tests PRIVATE user32)
    endif()
    add_test(NAME video COMMAND kairos_video_tests)

    add_executable(kairos_msg_tests tests/test_messages.cpp)
    target_link_libraries(kairos_msg_tests PRIVATE kairos_core)
    if(MSVC)
        target_compile_options(kairos_msg_tests PRIVATE /W4 /WX /permissive- /utf-8)
        target_link_options(kairos_msg_tests PRIVATE /SUBSYSTEM:CONSOLE,6.01)
    endif()
    add_test(NAME mensajes COMMAND kairos_msg_tests)
endif()
