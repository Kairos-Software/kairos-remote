# Aplicación Win32 de Kairos Remote. Se compila desde motor/CMakeLists.txt con los mismos
# presets (vista-* para el producto con v141_xp, win7-* para pruebas con v143).
add_executable(kairos_remote WIN32
    src/principal.cpp
    src/installation.cpp
    src/trabajador.cpp
    src/sesion.cpp
    src/conexion.cpp
    src/identidad.cpp
    src/inventario.cpp
    marca.rc)
# El manifiesto se incrusta en el recurso para admitir rutas de proyecto con espacios.
target_link_options(kairos_remote PRIVATE /MANIFEST:NO)
set_target_properties(kairos_remote PROPERTIES
    OUTPUT_NAME KairosRemote
    # Ejecutable autónomo en build/<preset>/Release.
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
target_link_libraries(kairos_remote PRIVATE kairos_core ws2_32 advapi32 crypt32 netapi32 gdiplus ole32 uuid shell32 user32 gdi32 version bcrypt comdlg32)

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

    # Prueba de diseño sin iniciar el trabajador ni conectar al panel.
    add_executable(kairos_ui_tests ../motor/tests/test_ui.cpp src/trabajador.cpp src/sesion.cpp
        src/installation.cpp src/conexion.cpp src/identidad.cpp src/inventario.cpp marca.rc)
    target_include_directories(kairos_ui_tests PRIVATE src)
    set_target_properties(kairos_ui_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
    target_link_libraries(kairos_ui_tests PRIVATE kairos_core ws2_32 advapi32 crypt32 netapi32 gdiplus ole32 uuid shell32 user32 gdi32 version bcrypt comdlg32)
    if(MSVC)
        target_compile_options(kairos_ui_tests PRIVATE /W4 /WX ${_kairos_estricto} /utf-8)
        target_link_options(kairos_ui_tests PRIVATE /MANIFEST:NO /SUBSYSTEM:CONSOLE,${_kairos_subsistema})
    endif()
    add_test(NAME interfaz COMMAND kairos_ui_tests)

    # Relay de prueba en loopback, con identidad y almacén simulados.
    add_executable(kairos_control_tests ../motor/tests/test_control.cpp src/sesion.cpp src/conexion.cpp)
    target_compile_definitions(kairos_control_tests PRIVATE KAIROS_TEST_CAPTURE)
    target_include_directories(kairos_control_tests PRIVATE src)
    set_target_properties(kairos_control_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
    target_link_libraries(kairos_control_tests PRIVATE kairos_core ws2_32 user32 bcrypt shell32 ole32 uuid)
    if(MSVC)
        target_compile_options(kairos_control_tests PRIVATE /W4 /WX ${_kairos_estricto} /utf-8)
        target_link_options(kairos_control_tests PRIVATE /SUBSYSTEM:CONSOLE,${_kairos_subsistema})
    endif()
    add_test(NAME control COMMAND kairos_control_tests)

    add_executable(kairos_transfer_tests ../motor/tests/test_transfer.cpp)
    target_include_directories(kairos_transfer_tests PRIVATE src)
    set_target_properties(kairos_transfer_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
    target_link_libraries(kairos_transfer_tests PRIVATE kairos_core bcrypt shell32 ole32 uuid)
    if(MSVC)
        target_compile_options(kairos_transfer_tests PRIVATE /W4 /WX ${_kairos_estricto} /utf-8)
        target_link_options(kairos_transfer_tests PRIVATE /SUBSYSTEM:CONSOLE,${_kairos_subsistema})
    endif()
    add_test(NAME archivos COMMAND kairos_transfer_tests)

    # Instalación y actualización en una carpeta y una clave del registro de prueba (entrada 042).
    add_executable(kairos_install_tests tests/test_install.cpp src/installation.cpp marca.rc)
    target_include_directories(kairos_install_tests PRIVATE src)
    set_target_properties(kairos_install_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
    target_link_libraries(kairos_install_tests PRIVATE advapi32 ole32 uuid shell32 user32 version)
    if(MSVC)
        set_property(TARGET kairos_install_tests PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
        target_compile_options(kairos_install_tests PRIVATE /W4 /WX ${_kairos_estricto} /utf-8)
        target_link_options(kairos_install_tests PRIVATE /MANIFEST:NO /SUBSYSTEM:CONSOLE,${_kairos_subsistema})
    endif()
    add_test(NAME instalacion COMMAND kairos_install_tests)
    set_tests_properties(control PROPERTIES TIMEOUT 20)
endif()
