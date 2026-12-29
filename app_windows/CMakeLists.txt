# Aplicación Win32 de Kairos Remote. Se compila desde motor/CMakeLists.txt con los mismos
# presets (vista-* para el producto con v141_xp, win7-* para pruebas con v143).
add_executable(kairos_remote WIN32
    src/principal.cpp
    src/trabajador.cpp
    src/sesion.cpp
    src/conexion.cpp
    src/identidad.cpp
    src/inventario.cpp
    marca.rc
    KairosRemote.manifest)
set_target_properties(kairos_remote PROPERTIES
    OUTPUT_NAME KairosRemote
    # Junto a kairos_core.dll y las pruebas: build/<preset>/Release
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
target_link_libraries(kairos_remote PRIVATE kairos_core ws2_32 advapi32 crypt32 netapi32 gdiplus ole32 shell32 user32 gdi32)

if(MSVC)
    set_property(TARGET kairos_remote PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    target_compile_options(kairos_remote PRIVATE /W4 /WX ${_kairos_estricto} /sdl /utf-8 /guard:cf)
    target_link_options(kairos_remote PRIVATE /guard:cf /DYNAMICBASE /NXCOMPAT)
    if(CMAKE_SIZEOF_VOID_P EQUAL 4)
        target_link_options(kairos_remote PRIVATE /SUBSYSTEM:WINDOWS,${_kairos_subsistema} /SAFESEH)
    else()
        target_link_options(kairos_remote PRIVATE /SUBSYSTEM:WINDOWS,${_kairos_subsistema})
    endif()
endif()

# Pruebas de la app (dirección del panel, identidad DPAPI, inventario, intercambio HTTP).
if(KAIROS_BUILD_TESTS)
    add_executable(kairos_app_tests tests/test_app.cpp src/conexion.cpp src/identidad.cpp src/inventario.cpp)
    target_include_directories(kairos_app_tests PRIVATE src)
    set_target_properties(kairos_app_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
    target_link_libraries(kairos_app_tests PRIVATE kairos_core ws2_32 advapi32 crypt32 netapi32 shell32 user32)
    if(MSVC)
        set_property(TARGET kairos_app_tests PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
        target_compile_options(kairos_app_tests PRIVATE /W4 /WX ${_kairos_estricto} /utf-8)
        target_link_options(kairos_app_tests PRIVATE /SUBSYSTEM:CONSOLE,${_kairos_subsistema})
    endif()
    add_test(NAME app COMMAND kairos_app_tests)
    add_test(NAME visor COMMAND kairos_app_tests --visor)

    # Relay de prueba en loopback, con identidad y almacén simulados.
    add_executable(kairos_control_tests ../motor/tests/test_control.cpp src/sesion.cpp src/conexion.cpp)
    target_include_directories(kairos_control_tests PRIVATE src)
    set_target_properties(kairos_control_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
    target_link_libraries(kairos_control_tests PRIVATE kairos_core ws2_32 user32)
    if(MSVC)
        target_compile_options(kairos_control_tests PRIVATE /W4 /WX ${_kairos_estricto} /utf-8)
        target_link_options(kairos_control_tests PRIVATE /SUBSYSTEM:CONSOLE,${_kairos_subsistema})
    endif()
    add_test(NAME control COMMAND kairos_control_tests)
    set_tests_properties(control PROPERTIES TIMEOUT 20)
endif()
