# App de Windows · Kairos Remote

Aplicación Win32 en C++ (GDI+) para Windows Vista SP2 a 11, en 32 y 64 bits. Es código propio (decisión 013). La versión 0.3.0 registra el equipo automáticamente y permite asistir por relay a equipos Windows y Android (entrada 038).

## Qué hace hoy

1. **Primer arranque:** genera un token secreto de 32 bytes con el generador criptográfico del motor y lo guarda cifrado con DPAPI **antes** de llamar al panel. Así cada reintento usa el mismo token y el equipo conserva su ID.
2. **En cada arranque:** pide el alta (`POST /api/v1/enroll`) con el inventario (nombre del equipo, versión de Windows, arquitectura real del sistema y versión de la app) y guarda el ID recibido.
   - **Inventario detallado (entrada 032):** marca y modelo del equipo (BIOS), procesador, memoria, usuario que ejecuta la app y cuentas locales habilitadas (`NetUserEnum`), y discos físicos con marca, modelo, conexión y capacidad, con sus unidades fijas (etiqueta, sistema de archivos, total y libre).
   - Todo funciona en Vista y sin permisos de administrador: los discos se abren sin acceso de lectura. Se vuelve a leer cada 10 minutos.
   - Si un disco no responde (Windows devuelve error 433), aparece sin capacidad y sus unidades quedan como «sin disco identificado».
3. **Señal de presencia:** envía `POST /api/v1/heartbeat` cada 30 s, o el intervalo que indique el panel.
4. **Si no hay conexión:** conserva y muestra el último ID, informa «Sin conexión» y reintenta con espera creciente (5, 10, 20, 40 y luego cada 60 s). Cuando el panel vuelve, se recupera sola.
5. **Ventana (diseño «Nébula», el mismo del panel web, entrada 027):** arranca maximizada y se adapta a cualquier tamaño y DPI.
   - Menú lateral con íconos vectoriales y el logotipo. Debajo de 900 px queda solo con íconos.
   - **Recibir asistencia:** el ID en grande con el anillo de cuatro colores del logotipo y el botón «Copiar ID» (también Ctrl+C).
   - **Dar asistencia:** ID remoto en tres bloques de tres cifras, contraseña opcional enmascarada y botón «Conectar».
   - Franja inferior con el estado real del panel, si la conexión es cifrada y los datos del equipo.
   - Resaltado y cursor de mano al pasar el mouse. Recientes y Favoritos muestran su estado vacío; F2 abre Ajustes.
6. **Sesiones remotas**. Después del alta se conecta al relay por TLS 1.3 en el puerto 8443, envía PING y se reconecta ante cortes.
   - **Dar asistencia**. Ingresá el ID y, si corresponde, la contraseña. Conectar pide los tres permisos. Podés cancelar mientras esperás. El visor indica «Control» o «Solo ver» y permite finalizar.
   - **Recibir asistencia**. El aviso identifica al técnico e indica lo que solicita. «Aceptar» concede los permisos solicitados, «Solo ver» concede únicamente la imagen y «Rechazar» o Esc cancela. La barra roja permanece visible durante la sesión y permite finalizarla, también cuando se entró con contraseña.
   - **Imagen**. Se captura el monitor principal con el cursor mediante GDI. VP8 apunta a 20 cuadros/s y 4000 kbps, con un cuadro clave cada 3 s. Se omiten cuadros antes de codificar si todavía hay uno pendiente de envío.
   - **Control**. El visor descuenta la barra y las bandas negras al calcular las coordenadas. Envía movimiento, botones izquierdo, derecho y medio, rueda y teclas virtuales. Al perder el foco libera las entradas pendientes. El equipo asistido las libera también al cortar la sesión.
   - **Portapapeles**. Con permiso se comparten los cambios de texto en ambos sentidos durante la sesión, hasta 262144 bytes UTF-8. Esto incluye información sensible que copies mientras está activa. «Solo ver» lo deja desactivado.

| Estado en pantalla | Cuándo |
|---|---|
| Conectando | Arrancando, todavía sin respuesta del panel |
| En línea | Alta correcta y última señal respondida |
| Sin conexión | Sin red, panel caído, 429 o 5xx. Se reintenta solo |
| Conexión no segura | Certificado inválido o TLS 1.3 imposible. No se envía ningún dato |
| Dado de baja | El panel respondió 403 al alta. Se vuelve a consultar cada 5 minutos |
| Rechazado | Otra respuesta inesperada (400, 401...). Se reintenta cada 5 minutos |
| Error local | No se pudo crear o guardar la identidad |

## Asistir a un teléfono Android

Conectate con el ID del teléfono. La persona tiene que confirmar la captura en Android en cada sesión, incluso si usaste una contraseña. El visor identifica Android en el título y ajusta la imagen al girar el teléfono. Las bandas negras quedan fuera del área de control.

Con permiso de control y accesibilidad habilitada en el teléfono, usá el clic izquierdo para tocar, mantenelo para un toque largo o arrastrá para deslizar. El clic derecho vuelve atrás y la rueda desplaza el contenido. La barra incorpora **Atrás**, **Inicio** y **Recientes** a la izquierda de **Finalizar**. En ventanas estrechas se muestran como íconos. En «Solo ver» se ocultan los tres botones.

El visor envía el texto en UTF-8 según la distribución del teclado local, incluidas las tildes y los símbolos de AltGr. Las teclas de navegación y los atajos Ctrl+A, Ctrl+C, Ctrl+X y Ctrl+V se envían como teclas. Con Windows y equipos que no indican la plataforma se conservan las teclas virtuales para toda la escritura.

## Seguridad

- **Acceso sin confirmación**. En F2 → Seguridad → Acceso sin confirmación → Configurar, marcá la casilla, ingresá la contraseña dos veces y guardá. Requiere un ID, al menos 8 caracteres y hasta 128 bytes en UTF-8. Para quitar el acceso, desmarcá la casilla y guardá. Si cambia el ID, volvé a configurar la contraseña. Sin contraseña siempre se pide autorización local.
- La prueba se deriva mediante PBKDF2-HMAC-SHA256 con 100000 iteraciones y la sal definida en el protocolo. Cinco fallos en diez minutos bloquean el acceso por contraseña durante diez minutos. El contador se conserva al reconectar el relay y se reinicia al cerrar la aplicación.
- La prueba es reutilizable. El TLS termina en el relay, por lo que quien lo opere podría repetirla. Usá una contraseña exclusiva para este equipo.
- **Límites de Windows**. Sin ejecutarse como administrador, la aplicación no puede controlar ventanas elevadas por UIPI. Tampoco controla el escritorio seguro de UAC. Algunos atajos como Alt+Tab pueden quedar en el equipo local.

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
- `acceso.bin` contiene solo la prueba de 32 bytes protegida con DPAPI para la cuenta de Windows y el ID de este equipo. Se elimina al desactivar el acceso.
- `identidad.bin`: token e ID, cifrados con DPAPI. Si no se puede descifrar (por ejemplo, porque se copió de otro usuario), se aparta como `.danado` y se crea una identidad nueva.
- `registro.log`: altas, cortes y recuperaciones, sin datos secretos. Al pasar de 256 KiB se rota a `.anterior`.

**Límite actual:** DPAPI ata la identidad al usuario de Windows. Cuando exista el servicio con instalador (etapa 08), la identidad pasará a `%ProgramData%`, con alcance de máquina y permisos solo para SYSTEM y Administradores, para que el ID sea uno por equipo.

## Compilar y probar

Se compila con el motor, con los mismos presets: `cmake --preset vista-x64` y `cmake --build --preset vista-x64`, o todo junto con `scripts\probar-todo.ps1`. El resultado es `motor\build\<preset>\Release\KairosRemote.exe` junto a `kairos_core.dll`.

`ctest` ejecuta `kairos_app_tests` (`tests/test_app.cpp`), que prueba:
- Direcciones del panel válidas e inválidas.
- Identidad y prueba de acceso con DPAPI, cambio de ID, borrado y archivo de identidad dañado.
- Inventario.
- Intercambio HTTP completo contra un servidor local (201, 403, cierre sin respuesta, basura y puerto cerrado).
- Dirección del relay (`tls://`, `tcp://` solo local, puerto obligatorio) y lector de tramas con entradas inválidas.

La prueba `visor` (`kairos_app_tests --visor`) comprueba el teclado Android, la conversión UTF-16 a UTF-8, los botones de navegación, el centrado y las coordenadas tras girar la imagen. Se puede ejecutar sin DPAPI.

`kairos_control_tests` verifica los eventos Win32 sin inyectarlos, el bloqueo por intentos y el intercambio de tramas con un relay simulado en 127.0.0.1 y una identidad de prueba.

## Opciones de línea de comandos (pruebas y soporte)

```
KairosRemote.exe [--panel URL] [--relay URL] [--ca-prueba ARCHIVO.pem] [--clave-alta CLAVE] [--datos CARPETA]
```

| Opción | Uso |
|---|---|
| `--panel` | Panel distinto del de producción (`https://kairosremote.grupokairosarg.com`). |
| `--relay` | Relay distinto del predeterminado (el servidor del panel en el puerto 8443): `tls://host:puerto`, o `tcp://127.0.0.1:puerto` sin cifrar, solo hacia este equipo. |
| `--ca-prueba` | Raíces PEM de prueba. Solo se aceptan con panel y relay locales, para probar TLS con certificados de prueba. |
| `--clave-alta` | Cabecera `X-Kairos-Alta`, si el panel la exige (`KAIROS_CLAVE_ALTA`). |
| `--datos` | Otra carpeta de identidad, para no tocar la del usuario durante las pruebas. Con esta opción no se aplica el control de instancia única. |

Prueba de punta a punta con el panel de desarrollo (ver docs/PANEL.md):

```powershell
& $py manage.py runserver 127.0.0.1:8770
motor\build\vista-x86\Release\KairosRemote.exe --panel http://127.0.0.1:8770 --datos $env:TEMP\kr-prueba
```

El equipo aparece en la vista Equipos del panel como «Sin asignar» y «En línea».

**Sesión entre dos instancias en la misma PC:** con el panel y `manage.py relay` corriendo, abrir dos copias con carpetas distintas (`--datos $env:TEMP\kr-tecnico` y `--datos $env:TEMP\kr-caja`). En una, escribir el ID de la otra y Conectar; en la otra, elegir «Solo ver» para evitar que el control y el portapapeles vuelvan al mismo escritorio. Probar el control completo entre dos PC distintas.

## Pendiente

- Servicio de Windows e instalador (identidad por máquina, inicio con el sistema).
- Transferencia de archivos y varios monitores (hoy solo el principal).
- Cifrado de punta a punta entre los dos equipos (hoy el TLS termina en el relay).
- Probar entre dos PC distintas y contra el relay de la VPS.
- Recurso de versión.
- Probar en Vista y 7 reales.

## Prueba local · entrada 024

1. Abrir Panel Kairos.cmd arranca el entorno local en http://127.0.0.1:8771/ingresar/. Mantener la consola abierta. Si ya está activo, usar directamente el enlace.
2. Probar Kairos Windows.cmd abre el cliente vista-x86 por separado. El alta y la señal actualizan Equipos. La identidad está en %LOCALAPPDATA%/KairosRemote/panel/prueba-interactiva. No copiarla. Cerrar el cliente antes de recompilar.
3. Ajustes o F2 abre diez categorías nativas incluso sin conexión. Flechas horizontales para categorías, verticales para opciones, Enter o espacio para cambiar y Esc para volver. preferencias.ini conserva los cambios. Inicio, color, fondo, tamaño y privacidad del ID tienen efecto local. Las opciones de sesiones, idioma y actualizaciones quedan guardadas para etapas futuras.
4. En Clientes crear el cliente y en Equipos abrir la ficha para asignarlo y editar el alias. Cerrar la app deja el panel activo. Las demos anteriores de HTML, SQLite y Node son independientes.

## Inicio · 025
Escribir nueve cifras en Inicio y pulsar Enter o Solicitar acceso. Retroceso corrige y Esc limpia o vuelve desde las listas. F2 abre y cierra Ajustes. El destino se valida localmente antes de enviar la solicitud. No hay servicio ni actualización de binarios implementada.
