cmake_minimum_required(VERSION 3.25)
project(KairosMotor VERSION 0.5.2 LANGUAGES C CXX)

# Requisito del propietario: Windows Vista SP2+ (x86 y x64) y Android 7 (API 24). Ver REQUISITOS.md
# y DECISION-TECNOLOGIA.md (entrada 020).
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(KAIROS_BUILD_TESTS "Compilar pruebas del núcleo" ON)
option(KAIROS_BUILD_APP "Compilar la aplicación Win32 (app_windows/)" ON)

# CRT estático en todo el árbol, incluidas las dependencias.
set(CMAKE_POLICY_DEFAULT_CMP0091 NEW)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
# Mínimo de Windows: "vista" (producto, toolset v141_xp) o "win7" (pruebas con v143).
set(KAIROS_WINDOWS_MINIMO "win7" CACHE STRING "vista o win7")
set_property(CACHE KAIROS_WINDOWS_MINIMO PROPERTY STRINGS vista win7)
if(KAIROS_WINDOWS_MINIMO STREQUAL "vista")
    set(_kairos_winnt 0x0600)
    set(_kairos_subsistema 6.00)
elseif(KAIROS_WINDOWS_MINIMO STREQUAL "win7")
    set(_kairos_winnt 0x0601)
    set(_kairos_subsistema 6.01)
else()
    message(FATAL_ERROR "KAIROS_WINDOWS_MINIMO debe ser vista o win7")
endif()
if(MSVC AND KAIROS_WINDOWS_MINIMO STREQUAL "vista" AND NOT CMAKE_GENERATOR_TOOLSET STREQUAL "v141_xp")
    message(FATAL_ERROR "Para Windows Vista se compila con el toolset v141_xp: la STL de v143 exige Windows 7.")
endif()
if(WIN32)
    # El mínimo rige también para las dependencias: el SDK no expone APIs posteriores.
    add_compile_definitions(_WIN32_WINNT=${_kairos_winnt} WINVER=${_kairos_winnt} WIN32_LEAN_AND_MEAN NOMINMAX)
endif()
# Modo estricto de C++: con v143 sí. Con v141_xp no, porque los encabezados del SDK 7.1A
# (objbase.h) no compilan con /permissive- (error C2760).
if(MSVC AND NOT CMAKE_GENERATOR_TOOLSET STREQUAL "v141_xp")
    set(_kairos_estricto /permissive-)
else()
    set(_kairos_estricto "")
endif()

# ---- Dependencias con versión y hash fijados (ver DEPENDENCIAS.md) ----------
include(FetchContent)
set(ENABLE_PROGRAMS OFF CACHE BOOL "" FORCE)
set(ENABLE_TESTING OFF CACHE BOOL "" FORCE)
set(MBEDTLS_FATAL_WARNINGS OFF CACHE BOOL "" FORCE)
set(USE_STATIC_MBEDTLS_LIBRARY ON CACHE BOOL "" FORCE)
set(USE_SHARED_MBEDTLS_LIBRARY OFF CACHE BOOL "" FORCE)
set(MSVC_STATIC_RUNTIME ON CACHE BOOL "" FORCE)
if(WIN32)
    # Entropía propia compatible con Vista (src/entropia_windows.c): la incluida en
    # TF-PSA-Crypto usa una bandera de BCryptGenRandom que Vista no tiene.
    set(TF_PSA_CRYPTO_CONFIG_SET "MBEDTLS_PSA_DRIVER_GET_ENTROPY" CACHE STRING "" FORCE)
    set(TF_PSA_CRYPTO_CONFIG_UNSET "MBEDTLS_PSA_BUILTIN_GET_ENTROPY" CACHE STRING "" FORCE)
endif()
FetchContent_Declare(mbedtls
    URL https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-4.1.2/mbedtls-4.1.2.tar.bz2
    URL_HASH SHA256=392215e5e4846df04e2f4c4516079303bd73edde837d8f3e68fb4d4d7ddf0126
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SYSTEM)
FetchContent_MakeAvailable(mbedtls)
if(WIN32)
    add_library(kairos_entropia STATIC src/entropia_windows.c)
    target_link_libraries(kairos_entropia PRIVATE tfpsacrypto bcrypt)
    target_link_libraries(tfpsacrypto PUBLIC kairos_entropia)
endif()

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

# libvpx 1.17.0 precompilada por scripts/compilar-libvpx.sh (su configure no usa CMake).
if(CMAKE_SIZEOF_VOID_P EQUAL 8)
    set(_kairos_arq x64)
else()
    set(_kairos_arq x86)
endif()
set(_kairos_toolset "${CMAKE_GENERATOR_TOOLSET}")
if(NOT _kairos_toolset)
    set(_kairos_toolset v143)
endif()
# Variable normal (no de caché): se recalcula siempre según toolset y arquitectura.
set(KAIROS_LIBVPX_DIR "${CMAKE_CURRENT_SOURCE_DIR}/build/deps/libvpx/${_kairos_toolset}-${_kairos_arq}")
if(NOT EXISTS "${KAIROS_LIBVPX_DIR}/lib/vpx.lib" AND WIN32)
    message(FATAL_ERROR "Falta libvpx en ${KAIROS_LIBVPX_DIR}. Ejecutar desde Git Bash: "
                        "bash scripts/compilar-libvpx.sh ${_kairos_arq} ${_kairos_toolset}")
endif()
add_library(kairos_vpx STATIC IMPORTED)
set_target_properties(kairos_vpx PROPERTIES IMPORTED_LOCATION "${KAIROS_LIBVPX_DIR}/lib/vpx.lib")
target_include_directories(kairos_vpx SYSTEM INTERFACE "${KAIROS_LIBVPX_DIR}/include")

add_library(kairos_core STATIC
    src/frame.cpp
    src/capture_gdi.cpp
    src/tls.cpp
    src/video_vp8.cpp
    src/messages.cpp
    src/access.cpp
    src/panel.cpp
)
target_include_directories(kairos_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(kairos_core PRIVATE mbedtls kairos_vpx kairos_pb)
target_compile_definitions(kairos_core
    PRIVATE KAIROS_VERSION="${PROJECT_VERSION}")
set_target_properties(kairos_core PROPERTIES CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)

if(MSVC)
    # VS 2022 con v141_xp (Vista) o v143 (Windows 7). VS 2026 (14.50) ya no compila para Windows 7.
    if(MSVC_VERSION GREATER_EQUAL 1950)
        message(FATAL_ERROR "Usar VS 2022 (v141_xp o v143): MSVC ${MSVC_VERSION} no admite Windows 7.")
    endif()
    # CRT estático: no depende del redistribuible ni de la UCRT del sistema.
    set_property(TARGET kairos_core PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    target_compile_definitions(kairos_core PUBLIC UNICODE _UNICODE)
    target_compile_options(kairos_core PRIVATE /W4 /WX ${_kairos_estricto} /sdl /utf-8 /guard:cf)
    target_link_libraries(kairos_core PRIVATE user32 gdi32)
    target_sources(kairos_core PRIVATE src/capture_dxgi.cpp)
    # El SDK 7.1A de v141_xp no trae DXGI 1.2. Solo esta unidad necesita las
    # declaraciones del SDK moderno, sin importar d3d11.dll ni dxgi.dll.
    if(CMAKE_GENERATOR_TOOLSET STREQUAL "v141_xp")
        set(_sdk "C:/Program Files (x86)/Windows Kits/10/Include/${CMAKE_VS_WINDOWS_TARGET_PLATFORM_VERSION}")
        set_source_files_properties(src/capture_dxgi.cpp PROPERTIES
            INCLUDE_DIRECTORIES "${_sdk}/um;${_sdk}/shared;${_sdk}/winrt")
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
        target_compile_options(kairos_tests PRIVATE /W4 /WX ${_kairos_estricto} /utf-8)
        target_link_options(kairos_tests PRIVATE /SUBSYSTEM:CONSOLE,${_kairos_subsistema})
        target_link_libraries(kairos_tests PRIVATE user32)
    endif()
    add_test(NAME nucleo COMMAND kairos_tests)

    add_executable(kairos_tls_tests tests/test_tls.cpp)
    target_link_libraries(kairos_tls_tests PRIVATE kairos_core mbedtls)
    if(MSVC)
        target_compile_options(kairos_tls_tests PRIVATE /W4 /WX ${_kairos_estricto} /utf-8)
        target_link_options(kairos_tls_tests PRIVATE /SUBSYSTEM:CONSOLE,${_kairos_subsistema})
    endif()
    add_test(NAME tls COMMAND kairos_tls_tests)

    add_executable(kairos_video_tests tests/test_video.cpp)
    target_link_libraries(kairos_video_tests PRIVATE kairos_core)
    if(MSVC)
        target_compile_options(kairos_video_tests PRIVATE /W4 /WX ${_kairos_estricto} /utf-8)
        target_link_options(kairos_video_tests PRIVATE /SUBSYSTEM:CONSOLE,${_kairos_subsistema})
        target_link_libraries(kairos_video_tests PRIVATE user32)
    endif()
    add_test(NAME video COMMAND kairos_video_tests)

    add_executable(kairos_msg_tests tests/test_messages.cpp)
    target_link_libraries(kairos_msg_tests PRIVATE kairos_core)
    if(MSVC)
        target_compile_options(kairos_msg_tests PRIVATE /W4 /WX ${_kairos_estricto} /utf-8)
        target_link_options(kairos_msg_tests PRIVATE /SUBSYSTEM:CONSOLE,${_kairos_subsistema})
    endif()
    add_test(NAME mensajes COMMAND kairos_msg_tests)

    add_executable(kairos_panel_tests tests/test_panel.cpp)
    target_link_libraries(kairos_panel_tests PRIVATE kairos_core)
    if(MSVC)
        target_compile_options(kairos_panel_tests PRIVATE /W4 /WX ${_kairos_estricto} /utf-8)
        target_link_options(kairos_panel_tests PRIVATE /SUBSYSTEM:CONSOLE,${_kairos_subsistema})
    endif()
    add_test(NAME panel COMMAND kairos_panel_tests)
endif()

# Aplicación Win32 (después de enable_testing para que ctest vea sus pruebas).
if(WIN32 AND KAIROS_BUILD_APP)
    add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../app_windows" "${CMAKE_BINARY_DIR}/app")
endif()
