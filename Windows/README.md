# App de Windows · Kairos Remote

Aplicación Win32 en C++ (GDI+) para Windows Vista SP2 a 11, en 32 y 64 bits. Es código propio (decisión 013). Hoy hace una sola cosa de punta a punta: **se registra sola en el panel y muestra el ID del equipo**.

## Qué hace hoy

1. **Primer arranque:** genera un token secreto de 32 bytes con el generador criptográfico del motor y lo guarda cifrado con DPAPI **antes** de llamar al panel. Así cada reintento usa el mismo token y el equipo conserva su ID.
2. **En cada arranque:** pide el alta (`POST /api/v1/enroll`) con el inventario (nombre del equipo, versión de Windows, arquitectura real del sistema y versión de la app) y guarda el ID recibido.
3. **Señal de presencia:** envía `POST /api/v1/heartbeat` cada 30 s, o el intervalo que indique el panel.
4. **Si no hay conexión:** conserva y muestra el último ID, informa «Sin conexión» y reintenta con espera creciente (5, 10, 20, 40 y luego cada 60 s). Cuando el panel vuelve, se recupera sola.
5. **Ventana (diseño «Nébula», el mismo del panel web, entrada 027):** arranca maximizada y se adapta a cualquier tamaño y DPI.
   - Menú lateral con íconos vectoriales y el logotipo. Debajo de 900 px queda solo con íconos.
   - **Recibir asistencia:** el ID en grande con el anillo de cuatro colores del logotipo y el botón «Copiar ID» (también Ctrl+C).
   - **Dar asistencia:** ID remoto en tres bloques de tres cifras, validación local y botón «Conectar».
   - Franja inferior con el estado real del panel, si la conexión es cifrada y los datos del equipo.
   - Resaltado y cursor de mano al pasar el mouse. Recientes y Favoritos muestran su estado vacío; F2 abre Ajustes.

| Estado en pantalla | Cuándo |
|---|---|
| Conectando | Arrancando, todavía sin respuesta del panel |
| En línea | Alta correcta y última señal respondida |
| Sin conexión | Sin red, panel caído, 429 o 5xx. Se reintenta solo |
| Conexión no segura | Certificado inválido o TLS 1.3 imposible. No se envía ningún dato |
| Dado de baja | El panel respondió 403 al alta. Se vuelve a consultar cada 5 minutos |
| Rechazado | Otra respuesta inesperada (400, 401...). Se reintenta cada 5 minutos |
| Error local | No se pudo crear o guardar la identidad |

## Seguridad

- **TLS:** solo TLS 1.3, con el Mbed TLS del motor. No se usa WinHTTP porque en Windows Vista no negocia TLS 1.2 ni 1.3.
- **Certificado del panel:** se valida la cadena contra las raíces incluidas en la app (ISRG Root X1 y X2 de Let's Encrypt, en `src/raices_panel.h`), además de la vigencia y el nombre. No se usa el almacén de Windows, que en Vista y 7 suele estar desactualizado.
- **Sin cifrar:** `http://` solo se acepta hacia el propio equipo (127.0.0.1, ::1 o localhost), para pruebas.
- **Token:**
  - Viaja solo dentro de TLS.
  - Nunca se escribe en el registro.
  - En disco queda cifrado con DPAPI y entropía propia de la app.
  - Los búferes que lo contienen se borran después de usarlos.
- **Respuestas del panel:** se tratan como no confiables. El motor valida estado, cabeceras, tamaño (64 KiB como máximo) y JSON, y exige un ID de 9 cifras.

## Archivos del equipo

En `%LOCALAPPDATA%\KairosRemote\equipo\`:
- `identidad.bin`: token e ID, cifrados con DPAPI. Si no se puede descifrar (por ejemplo, porque se copió de otro usuario), se aparta como `.danado` y se crea una identidad nueva.
- `registro.log`: altas, cortes y recuperaciones, sin datos secretos. Al pasar de 256 KiB se rota a `.anterior`.

**Límite actual:** DPAPI ata la identidad al usuario de Windows. Cuando exista el servicio con instalador (etapa 08), la identidad pasará a `%ProgramData%`, con alcance de máquina y permisos solo para SYSTEM y Administradores, para que el ID sea uno por equipo.

## Compilar y probar

Se compila con el motor, con los mismos presets: `cmake --preset vista-x64` y `cmake --build --preset vista-x64`, o todo junto con `Herramientas\probar-todo.ps1`. El resultado es `Motor\build\<preset>\Release\KairosRemote.exe` junto a `kairos_core.dll`.

`ctest` ejecuta `kairos_app_tests` (`tests/test_app.cpp`), que prueba:
- Direcciones del panel válidas e inválidas.
- Identidad DPAPI: guardar, leer, que no quede en claro y archivo dañado.
- Inventario.
- Intercambio HTTP completo contra un servidor local (201, 403, cierre sin respuesta, basura y puerto cerrado).

## Opciones de línea de comandos (pruebas y soporte)

```
KairosRemote.exe [--panel URL] [--ca-prueba ARCHIVO.pem] [--clave-alta CLAVE] [--datos CARPETA]
```

| Opción | Uso |
|---|---|
| `--panel` | Panel distinto del de producción (`https://kairosremote.grupokairosarg.com`). |
| `--ca-prueba` | Raíces PEM de prueba. Solo se aceptan con un panel local, para probar TLS con un proxy de pruebas. |
| `--clave-alta` | Cabecera `X-Kairos-Alta`, si el panel la exige (`KAIROS_CLAVE_ALTA`). |
| `--datos` | Otra carpeta de identidad, para no tocar la del usuario durante las pruebas. Con esta opción no se aplica el control de instancia única. |

Prueba de punta a punta con el panel de desarrollo (ver Panel/README.md):

```powershell
& $py manage.py runserver 127.0.0.1:8770
Motor\build\vista-x86\Release\KairosRemote.exe --panel http://127.0.0.1:8770 --datos $env:TEMP\kr-prueba
```

El equipo aparece en la vista Equipos del panel como «Sin asignar» y «En línea».

## Pendiente

- Servicio de Windows e instalador (identidad por máquina, inicio con el sistema).
- Sesiones: sockets, relay y la primera sesión «solo ver».
- Recurso de versión.
- Probar en Vista y 7 reales.

## Prueba local · entrada 024

1. Abrir Panel Kairos.cmd arranca el entorno local en http://127.0.0.1:8771/ingresar/. Mantener la consola abierta. Si ya está activo, usar directamente el enlace.
2. Probar Kairos Windows.cmd abre el cliente vista-x86 por separado. El alta y la señal actualizan Equipos. La identidad está en %LOCALAPPDATA%/KairosRemote/panel/prueba-interactiva. No copiarla. Cerrar el cliente antes de recompilar.
3. Ajustes o F2 abre diez categorías nativas incluso sin conexión. Flechas horizontales para categorías, verticales para opciones, Enter o espacio para cambiar y Esc para volver. preferencias.ini conserva los cambios. Inicio, color, fondo, tamaño y privacidad del ID tienen efecto local. Las opciones de sesiones, idioma y actualizaciones quedan guardadas para etapas futuras.
4. En Clientes crear el cliente y en Equipos abrir la ficha para asignarlo y editar el alias. Cerrar la app deja el panel activo. Las demos anteriores de HTML, SQLite y Node son independientes.

## Inicio · 025
Escribir nueve cifras en Inicio y pulsar Enter o Solicitar acceso. Retroceso corrige y Esc limpia o vuelve desde las listas. F2 abre y cierra Ajustes. El destino se valida localmente, sin enviar solicitudes. No hay servicio ni actualización de binarios implementada.
