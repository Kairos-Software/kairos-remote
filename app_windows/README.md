# App de Windows · Kairos Remote

Aplicación Win32 en C++ (GDI+) para Windows Vista SP2 a 11, en 32 y 64 bits. Es código propio (decisión 013). La versión 0.8.1 registra el equipo automáticamente y permite asistir por relay a equipos Windows y Android (entrada 039).

## Qué hace hoy

1. **Primer arranque:** genera un token secreto de 32 bytes con el generador criptográfico del motor y lo guarda cifrado con DPAPI **antes** de llamar al panel. Así cada reintento usa el mismo token y el equipo conserva su ID.
2. **En cada arranque:** pide el alta (`POST /api/v1/enroll`) con el inventario (nombre del equipo, versión de Windows, arquitectura real del sistema y versión de la app) y guarda el ID recibido.
   - **Inventario detallado (entrada 032):** marca y modelo del equipo (BIOS), procesador, memoria, usuario que ejecuta la app y cuentas locales habilitadas (`NetUserEnum`), y discos físicos con marca, modelo, conexión y capacidad, con sus unidades fijas (etiqueta, sistema de archivos, total y libre).
   - **Entrada 054 (0.8.1):** número de serie y número de parte (SKU) del equipo desde la tabla SMBIOS (`GetSystemFirmwareTable`, cargada en tiempo de ejecución; se descartan textos de relleno como «To be filled by O.E.M.»), versiones de Microsoft Office instaladas (programas desinstalables de las vistas de 32 y 64 bits, sin componentes sueltos, releída cada 15 minutos) y si la app inicia con Windows.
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
   - **Dar asistencia**. Ingresá el ID y, si corresponde, la contraseña. Conectar pide ver, controlar, compartir el portapapeles y transferir archivos. Podés cancelar mientras esperás. El visor indica «Control» o «Solo ver» y permite finalizar.
   - **Recibir asistencia**. El aviso identifica al técnico e indica lo que solicita. «Aceptar» concede los permisos solicitados salvo archivos si no se activó esa opción, «Solo ver» concede únicamente la imagen y «Rechazar» o Esc cancela. La barra roja permite finalizar la sesión incluso con acceso por contraseña. El modo privacidad la cubre temporalmente en el equipo asistido.
   - **Imagen**. En Windows 8 o posterior se intenta duplicar el monitor principal por DXGI. Si no está disponible, se pierde el acceso o la pantalla está rotada, se usa GDI, también en Vista y 7. Con flujo negociado el cursor viaja por separado. VP8 usa por defecto 30 cuadros/s y 8000 kbps. Se omiten imágenes idénticas y capturas con un envío pendiente. Sin flujo, tras tres segundos sin un cuadro clave se fuerza uno en el próximo cambio. La red decodifica fuera de la interfaz y el visor toma la última imagen disponible con doble búfer.
   - **Control**. El visor descuenta la barra y las bandas negras al calcular las coordenadas. Envía movimiento, botones izquierdo, derecho y medio, rueda y teclas virtuales. Al perder el foco libera las entradas pendientes. El equipo asistido las libera también al cortar la sesión.
   - **Portapapeles**. Con permiso se comparten los cambios de texto en ambos sentidos durante la sesión, hasta 262144 bytes UTF-8. Esto incluye información sensible que copies mientras está activa. «Solo ver» lo deja desactivado. La ventana principal recibe los avisos aunque el visor tenga el foco. Si el registro falla se consulta el número de secuencia. Se reintenta la apertura sin bloquear la interfaz y se difiere el control recibido mientras Windows escribe el texto. Al conectar, el técnico también puede compartir el texto que ya tenía copiado. El texto recibido de otro equipo no se reenvía al cambiar de pestaña. Android puede impedir la lectura cuando la app está en segundo plano.

| Estado en pantalla | Cuándo |
|---|---|
| Conectando | Arrancando, todavía sin respuesta del panel |
| En línea | Alta correcta y última señal respondida |
| Sin conexión | Sin red, panel caído, 429 o 5xx. Se reintenta solo |
| Conexión no segura | Certificado inválido o TLS 1.3 imposible. No se envía ningún dato |
| Dado de baja | El panel respondió 403 al alta. Se vuelve a consultar cada 5 minutos |
| Rechazado | Otra respuesta inesperada (400, 401...). Se reintenta cada 5 minutos |
| Error local | No se pudo crear o guardar la identidad |

## Varias conexiones y pestañas (0.8.0, entrada 053)

Inicio queda fijo. Conectar desde Inicio o Mis equipos abre y selecciona una pestaña por destino. Si ya hay un pedido o un visor de ese equipo, se selecciona la misma pestaña. El nombre usa el alias, el nombre del equipo o el ID. Un pedido rechazado o una conexión interrumpida conserva el motivo y permite reconectar sin guardar la contraseña anterior.

- Fuera del visor, Ctrl+Tab y Ctrl+Mayús+Tab recorren las pestañas y Ctrl+W cierra la actual. También podés usar la X o el botón central del mouse. El visor envía el teclado al equipo remoto cuando tiene el foco. Su barra permite volver a Inicio. Pantalla completa oculta las pestañas.
- Al cerrar la ventana con conexiones salientes, elegí cortar las conexiones, seguir en la bandeja o cancelar. Las sesiones entrantes pueden continuar en la bandeja. Salir y cambiar de cuenta terminan todas.
- Las solicitudes de asistencia se muestran de a una. La barra local identifica a cada técnico y permite cortar por separado o cortar todas. Cada uno tiene sus permisos, monitor, captura VP8, flujo, chat y transferencias. Todos los autorizados para controlar comparten el mouse y el teclado físicos. La privacidad continúa mientras algún técnico autorizado la mantenga activa, con vigilancia de cinco segundos por sesión.
- Las pestañas en segundo plano conservan los textos recibidos hasta su selección. Windows tiene un único portapapeles físico. El equipo asistido aplica el texto del técnico antes de procesar la entrada pendiente de esa sesión.
- Con el relay de 053 se admiten hasta 16 sesiones simultáneas entre pedidos y conexiones de ambos roles, incluso en cadena. Los extremos anteriores mantienen una sola sesión. El servicio limita las solicitudes a diez por minuto.

## Pantallas, privacidad y sistema (0.7.0, entrada 052)

La barra del visor ofrece las herramientas que negocian ambos extremos. En ventanas angostas se agrupan en **Opciones**. Con Windows 0.6.0 o anterior y con Android 0.5.0 se conserva el funcionamiento anterior.

- **Pantalla 1** es la principal. Si hay más de una, elegí otra o **Todas**, también en «Solo ver». Al conectar o quitar un monitor se vuelve a la principal. GDI captura las áreas adicionales. El puntero y los clics se ajustan a la selección aunque haya pantallas a la izquierda o arriba. El video se reduce si supera unos 4,2 millones de píxeles.
- **Privacidad** requiere control concedido. La pantalla local muestra «Un técnico está trabajando en este equipo» y se bloquean el teclado y el mouse físicos. El técnico puede desactivarla con el mismo botón. **Ctrl+Alt+Supr** abre el escritorio seguro local. Se retira la cubierta al finalizar o cortar, perder control, cambiar la configuración de pantallas o pasar 5 segundos sin datos del técnico.
- En **Ajustes → Privacidad → Permitir modo privacidad** se puede impedir su uso. La preferencia `privacyMode` está activada por omisión. La cubierta requiere Windows 10 versión 2004 o posterior, exclusión de captura verificada y ambos ganchos instalados. Si falla algún requisito se informa el motivo al técnico.
- **Sistema → Bloquear** requiere control. Esta versión no puede escribir una contraseña en la pantalla de bloqueo. **Cerrar sesión de Windows** pide confirmación al técnico antes de solicitar el cierre de programas y de la sesión del usuario. Se pueden perder los cambios sin guardar. Es distinto de cerrar la cuenta del panel en Mis equipos.

## Gestor de archivos (055)

Con el permiso de archivos y las funciones 2 y 64, **Archivos** abre una ventana del técnico por conexión. El permiso de archivos comienza desactivado en la aceptación manual. El aviso explica que habilita leer, modificar y eliminar. La sesión con contraseña conserva la concesión de los permisos solicitados y compatibles. El asistido mantiene la barra de sesión y puede cortar en cualquier momento.

- Abrí una unidad o carpeta en ambos paneles. Seleccioná con Ctrl o Mayús y elegí **Cargar** o **Descargar**, o arrastrá al otro panel. También podés soltar sobre el panel remoto desde el Explorador. Si hay gestor pero falta la función 256 o el control, al soltar sobre el visor se abre el gestor. Elegí el destino y pulsá Cargar.
- F2 renombra, Supr pide confirmación para enviar a la Papelera, F5 actualiza y Retroceso sube un nivel. Ctrl+L edita la ruta. Doble clic o Enter entra en una carpeta. Los archivos no se ejecutan. La lista muestra las primeras 20 000 entradas admitidas. Se omiten enlaces de reanálisis, nombres incompatibles y rutas fuera del límite de Win32.
- El destino queda fijado al encolar cada selección. Ante coincidencias elegí reemplazar, omitir o mantener ambos. Reemplazar una carpeta combina el contenido y conserva los archivos ajenos. Cancelar o cerrar el gestor interrumpe la cola y conserva lo ya confirmado. La Papelera se solicita solo en unidades fijas con Papelera consultable. La posibilidad de recuperar un elemento depende de Windows y de su configuración.
- `file_window.inc`, `file_paint.inc` y `file_input.inc` implementan la interfaz. `file_browser.inc`, `file_manager.inc`, `transfer.h` y `transfer_worker.inc` resuelven las órdenes fuera del hilo de interfaz. El asistido no recibe una ventana por una operación del gestor. El envío manual desde su barra sigue disponible.
- Sin el bit 64, incluidas las versiones anteriores y Android, se conserva el flujo de 051 según los permisos y funciones que admita el otro extremo.

## Archivos, chat y nota (0.6.0, entrada 051)

- En el aviso de asistencia, activá **Transferir archivos** antes de aceptar si querés permitir envíos en ambos sentidos. Con contraseña se concede automáticamente si se pidió. **Solo ver** impide los envíos. Los botones se ocultan si el otro extremo o el relay no negoció la función.
- El técnico puede arrastrar archivos y carpetas al visor o usar **Archivos** para elegir uno o varios archivos. El asistido puede expandir la barra roja y elegir **Enviar archivo**. Se conservan las subcarpetas, incluso vacías. Se admiten hasta 4096 elementos, 32 niveles de anidación, 2 GiB por archivo y 4 GiB declarados por sentido en cada sesión. Se rechazan enlaces de sistema de archivos y rutas que superen los límites de Win32.
- La ventana muestra el progreso por archivo, la velocidad y el tiempo estimado. **Cancelar** detiene el lote en ese sentido y elimina el parcial. Los elementos ya confirmados quedan guardados. El receptor verifica el SHA-256 antes de publicar la copia en `Descargas\Kairos Remote`. Agrega ` (2)`, ` (3)`, etc. si el nombre ya existe. **Abrir carpeta** abre el destino. La app nunca ejecuta lo recibido.
- **Chat** abre una ventana Nébula independiente para cada sesión en ambos extremos. Enter envía texto plano. Al llegar un mensaje se muestra el chat y titila el botón de la barra de tareas. El historial del chat es local y se descarta al terminar. La función requiere que ambos equipos la negocien y admite hasta 2000 caracteres por mensaje.
- Al terminar como técnico, elegí **Omitir** o escribí una **Nota de la sesión** de hasta 2000 caracteres y pulsá **Guardar**. El hilo del panel la envía por HTTPS con el token del equipo. Si el envío falla, el cuadro conserva el texto para reintentar. Solo se guarda la nota en el historial de Sesiones.
- `kairos_transfer_tests` prueba dos extremos con carpetas temporales. `kairos_control_tests` comprueba permisos y negociación contra un relay de prueba. Para validar con dos PC, ensayá una sesión con y otra sin archivos, un lote con nombres repetidos y carpetas vacías, cancelación durante la copia, chat con el visor a pantalla completa y la nota en el historial.

## Asistir a un teléfono Android

Conectate con el ID del teléfono. La persona tiene que confirmar la captura en Android en cada sesión, incluso si usaste una contraseña. El visor identifica Android en el título y ajusta la imagen al girar el teléfono. Las bandas negras quedan fuera del área de control.

Con permiso de control y accesibilidad habilitada en el teléfono, usá el clic izquierdo para tocar, mantenelo para un toque largo o arrastrá para deslizar. El clic derecho vuelve atrás y la rueda desplaza el contenido. La barra incorpora **Atrás**, **Inicio** y **Recientes** a la izquierda de **Finalizar**. En ventanas estrechas se muestran como íconos. En «Solo ver» se ocultan los tres botones.

El visor envía el texto en UTF-8 según la distribución del teclado local, incluidas las tildes y los símbolos de AltGr. Las teclas de navegación y los atajos Ctrl+A, Ctrl+C, Ctrl+X y Ctrl+V se envían como teclas. Con Windows y equipos que no indican la plataforma se conservan las teclas virtuales para toda la escritura.

## Portable e instalación por usuario

Cada arquitectura tiene un único `KairosRemote.exe` con el motor y el CRT estáticos. Se puede abrir desde Descargas. Las dos copias usan la misma carpeta de identidad y preferencias. El mutex incluye el SID del usuario dentro de la sesión de Windows. Al abrir otra copia se trae al frente la ventana activa.

- **Ajustes → General → Instalar en este equipo** copia el programa a `%LOCALAPPDATA%\Programs\Kairos Remote\` y crea un acceso directo en el menú Inicio. La sesión actual sigue activa. La próxima apertura normal usa la copia instalada.
- Al cerrar la portable se puede elegir **Instalar** o **Ahora no**. Activá **No volver a preguntar** antes de elegir Ahora no para guardar esa preferencia.
- **Iniciar con Windows** administra el valor KairosRemote de `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`. Usa `/segundo-plano` para conectarse al panel y al relay con un ícono en la bandeja. Un clic abre la ventana. Si se mueve la portable, hay que volver a activar el inicio. Al instalar, el inicio activo pasa a apuntar a la copia instalada.
- **Bandeja (entrada 050, 0.5.7):** como AnyDesk o TeamViewer, el ícono de Kairos Remote está siempre en la bandeja mientras la app está abierta, con el ID en la descripción.
  - **Cerrar la ventana (X o Alt+F4) la oculta**: el equipo sigue conectado al panel y al relay y puede recibir asistencia. La primera vez se muestra un aviso.
  - Un clic en el ícono abre la ventana. El menú del botón derecho tiene «Abrir Kairos Remote», «Copiar mi ID» (se desactiva con «Impedir copiar el ID») y «Salir». Si hay una sesión en curso, «Salir» pide confirmación.
  - Ajustes → Seguridad → «Seguir disponible al cerrar» (activada por omisión, clave `closeToTray` de `preferencias.ini`). Al apagarla, cerrar la ventana sale de la app como antes.
  - Si el Explorador se reinicia, el ícono vuelve a aparecer (`TaskbarCreated`).
  - **Entrada 054 (0.8.1):** el menú suma «Buscar actualizaciones» (entre «Copiar mi ID» y «Salir»), y el resultado se muestra como globo del ícono.
- **Actualización automática (047, ajustada en 054):** la copia instalada busca a los 90 s y cada 6 h, **solo si no hay ninguna sesión** (técnico o asistido, en cualquier pestaña); si la hay, vuelve a probar cada 10 minutos. Instala, verifica y se reinicia cuando no hay sesión. Respeta «Solo actualizar a mano»; la copia portátil solo avisa.
- **Contraseña de acceso en el panel (054):** al guardar o quitar la contraseña de «Acceso sin confirmación», el trabajador la envía a `POST /api/v1/equipo/clave-acceso` (`kr_panel_build_access_password_request`). Mientras no se confirma, queda pendiente en `acceso.bin` cifrada con DPAPI junto con la prueba, y se reintenta de 30 s a 30 min. Las contraseñas configuradas antes de la 0.8.1 no se pueden subir: el equipo solo guardaba la prueba.
- **Historial de versiones (054):** Ajustes → Acerca de lista cada versión con fecha, hora (de Argentina) y resumen, la más nueva arriba y la que corre marcada como «Actual» (`src/changelog.h`, `src/changelog_ui.inc`). Al publicar una versión se agrega una entrada arriba; una prueba exige que coincida con `marca.rc`.
- **Mis equipos (0.5.8):** botón «Cerrar sesión» junto al buscador, además del de Ajustes → Cuenta.
- Para desinstalar, cerrá la aplicación y usá Aplicaciones de Windows. La entrada `HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall\KairosRemote` ejecuta `/desinstalar` y pide confirmación. Se conservan la identidad, la configuración y la prueba de acceso del usuario. Si Windows mantiene abierto el ejecutable, queda un archivo temporal en `%TEMP%` hasta la limpieza de temporales.
- Los modos de prueba con opciones `--…` no ofrecen instalar ni cambiar el inicio con Windows.
- **Límite de esta etapa**. La instalación no pide elevación. Sin un servicio de Windows instalado por un administrador no se puede ver ni controlar la pantalla de inicio de sesión ni el escritorio seguro de UAC. El servicio queda para una etapa posterior.

## Ajustes y cuenta

F2 abre Ajustes. Se puede usar el mouse o las flechas, Enter y Esc. Se guardan las preferencias locales en `preferencias.ini`.

- **Cuenta** vincula el equipo mediante `POST /api/v1/vincular` por HTTPS con el token del equipo y los campos `usuario` y `clave`. El hilo del panel borra los búferes de la contraseña después de usarlos. No se escribe en disco ni en el registro. **Cerrar sesión** llama a `POST /api/v1/desvincular`. La vinculación se confirma con el ID del equipo y se actualiza con el alta y las señales. Si el panel devuelve solo el usuario, se muestra ese dato.
- **Seguridad** permite bloquear las solicitudes entrantes, incluso las que traen prueba de acceso. El permiso sugerido resalta una acción al recibir la solicitud. La persona conserva la decisión final.
- **Pantalla** cambia el video que transmite este equipo, incluso durante una sesión. Se puede elegir entre 15, 20 y 30 FPS y entre 1,8, 4 y 8 Mbps. Son objetivos sujetos a la capacidad de la PC y la red.
- **Privacidad** controla la visibilidad y copia del ID. **Apariencia** ajusta el acento, el fondo y el tamaño del ID. **Acerca de** muestra la versión.

## Seguridad

- **Acceso sin confirmación**. En F2 → Seguridad → Acceso sin confirmación → Configurar, activá el interruptor, ingresá la contraseña dos veces y guardá. Requiere un ID, al menos 8 caracteres y hasta 128 bytes en UTF-8. Para quitar el acceso, apagá el interruptor y guardá. Si cambia el ID, volvé a configurar la contraseña. Sin contraseña siempre se pide autorización local.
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

Se compila con el motor, con los mismos presets: `cmake --preset vista-x64` y `cmake --build --preset vista-x64`, o todo junto con `scripts\probar-todo.ps1`. El resultado es `motor\build\<preset>\Release\KairosRemote.exe` sin DLL propias. `python scripts/empaquetar_produccion.py CARPETA` copia los ejecutables Vista como `KairosRemote-windows-x86.exe` y `KairosRemote-windows-x64.exe`, con `.sha256` y `.version` sobre el mismo nombre base.

`ctest` ejecuta `kairos_app_tests` (`tests/test_app.cpp`), que prueba:
- Direcciones del panel válidas e inválidas.
- Identidad y prueba de acceso con DPAPI, cambio de ID, borrado y archivo de identidad dañado.
- Inventario.
- Intercambio HTTP completo contra un servidor local (201, 403, cierre sin respuesta, basura y puerto cerrado).
- Dirección del relay (`tls://`, `tcp://` solo local, puerto obligatorio) y lector de tramas con entradas inválidas.

La prueba `visor` (`kairos_app_tests --visor`) comprueba el teclado Android, la conversión UTF-16 a UTF-8, los botones de navegación, el centrado y las coordenadas tras girar la imagen. Se puede ejecutar sin DPAPI.

`kairos_control_tests` verifica los eventos Win32 sin inyectarlos, el bloqueo por intentos y el intercambio de tramas con un relay simulado en 127.0.0.1 y una identidad de prueba. Simula el portapapeles bloqueado y sin listener, el pegado diferido y el video estático. Con `--fps` mide 90 intervalos de video sintético de 1280×720 hasta el receptor TCP local, sin TLS ni red externa.

La prueba `interfaz` utiliza ventanas ocultas y comprueba Inicio y Ajustes en cuatro tamaños, además de los cuadros de acceso, cuenta e instalación. `kairos_ui_tests.exe --preview` guarda vistas PNG en la carpeta de ejecución.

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

- Servicio de Windows con identidad por máquina.
- Validación física con varios monitores, privacidad, bloqueo y cierre de Windows en equipos de prueba.
- Cifrado de punta a punta entre los dos equipos (hoy el TLS termina en el relay).
- Probar entre dos PC distintas y contra el relay de la VPS.
- Probar en Vista y 7 reales.

## Prueba local · entrada 024

1. Abrir Panel Kairos.cmd arranca el entorno local en http://127.0.0.1:8771/ingresar/. Mantener la consola abierta. Si ya está activo, usar directamente el enlace.
2. Probar Kairos Windows.cmd abre el cliente vista-x86 por separado. El alta y la señal actualizan Equipos. La identidad está en %LOCALAPPDATA%/KairosRemote/panel/prueba-interactiva. No copiarla. Cerrar el cliente antes de recompilar.
3. Ajustes o F2 abre las siete categorías nativas. Las operaciones de cuenta necesitan HTTPS y conexión al panel.
4. En Clientes crear el cliente y en Equipos abrir la ficha para asignarlo y editar el alias. Cerrar la app deja el panel activo. Las demos anteriores de HTML, SQLite y Node son independientes.

## Inicio · 025
Escribir nueve cifras en Inicio y pulsar Enter o Solicitar acceso. Retroceso corrige y Esc limpia o vuelve desde las listas. F2 abre y cierra Ajustes. El destino se valida localmente antes de enviar la solicitud. No hay servicio ni actualización de binarios implementada.

## 055 B · Chat y ajustes remotos

En Inicio, ingresá el ID y elegí **Chat**. También podés usar el clic derecho sobre una fila de Mis equipos. El primer envío abre la conversación. **Conectar** está disponible sin esperar una respuesta. El asistido recibe una ventana sobre las demás sin tomar el foco. Ocultarla o leer el mensaje mantiene el recordatorio cada cinco minutos. Responder lo detiene. El chat previo conserva su ventana al iniciar la sesión. Cerrar desde el técnico, desconectar o vencer la conversación termina los recordatorios.

El chat de sesión sigue usando CHAT 13. Cada conexión tiene su historial en memoria (últimos 128 mensajes), ventana, contador y borrador. Enter envía y Mayús+Enter agrega una línea. La rueda recorre el historial. El contador aparece desde 1800 de 2000 caracteres.

**Ajustes** aparece dentro del visor con control concedido y función 128 común. Volver o Esc regresa al escritorio. La pestaña conserva su borrador. Se editan el nombre, Abrir en Ajustes, inicio con Windows, Seguridad, Privacidad, Pantalla, Apariencia y «Solo actualizar a mano» (decisión del propietario, 055: sin aviso en el equipo asistido, siempre con control concedido; cada cambio queda en Sesiones del panel sin valores). La contraseña de acceso se cambia con «Cambiar» (operación ACCESS): el asistido calcula la prueba y la sube al panel como en 054. La instalación solo se informa. Cuenta queda fuera. Acerca de permite consultar desde el equipo asistido si el panel tiene una versión más reciente. La consulta remota no instala paquetes. El equipo asistido aplica las opciones editables por el camino de Aplicar y protege los cambios locales pendientes.

La implementación se reparte entre `chat_ui.inc`, `remote_settings.inc`, `sesion_ui.inc` y las colas de `sesion.cpp`. Para generar las muestras se ejecuta `kairos_ui_tests.exe --preview` en un directorio de pruebas y se toman solo los PNG con prefijo 055.

**Nombre en el chat (055).** Ajustes → Privacidad → «Nombre en el chat» define cómo te ven al chatear (clave `nombreChat` de `preferencias.ini`; vacío usa el nombre del equipo). Se envía en el chat previo y al pedir una sesión. Quien recibe ve solo ese nombre con una marca de verificado cuando el relay confirma que la app del técnico tiene iniciada la sesión de un usuario activo del panel; si no, la cabecera muestra «SIN VERIFICAR» con el ID.

## 056 · Correcciones de la 0.8.2 (Windows 0.8.3)

- **Chat previo sin conexión:** el envío rechazaba los mensajes que llevaban el nombre del chat (regla anterior al «Nombre en el chat»). Ahora el nombre viaja y solo se rechaza la marca de verificado, que pone el relay.
- **Chat:** ventana más compacta (400 × 500 a 100 %), barra de título oscura con el ícono de Kairos Remote (`DWMWA_USE_IMMERSIVE_DARK_MODE`, cargada en tiempo de ejecución; en Windows anteriores queda la barra normal), título «Kairos Remote · Chat · …» y globo de chat en la cabecera. En el técnico, el chat de la sesión queda **anclado a la derecha del visor de su pestaña** (no se mezcla con otras conexiones) y la imagen remota se achica para dejarle lugar; se cierra con su X. Al conectarse con un equipo con el que había un chat previo, la conversación pasa al chat de la pestaña.
- **Barra del asistido:** «Recibiendo Asistencia Técnica · Mostrar Opciones».
- **Contraseña de acceso en el panel:** si te conectás con contraseña y el equipo la acepta, la app del técnico la guarda en el panel (cifrada, con la sesión del panel iniciada y permiso para cambiar equipos). Las contraseñas configuradas antes de la 0.8.1 no se pueden leer del equipo, así que esta es la forma de cargarlas sin volver a escribirlas en cada equipo.
- **Registro de la asistencia:** al terminar una sesión, ventana nueva con el diseño de Kairos: etiquetas rápidas (Instalación, Actualización, Configuración, Impresora, Red / Internet, Correo, Mantenimiento, Capacitación) y detalle opcional. Se guarda como nota de la sesión y el panel la muestra en Sesiones y en la ficha del equipo («Historial de asistencias»).

## 057 · Copiar y pegar archivos

Con dos Windows compatibles y **Transferir archivos** concedido, podés copiar sin abrir el gestor.

- Para enviar con control, copiá archivos o carpetas en el Explorador de tu PC. Elegí el escritorio o una carpeta en el visor y pulsá **Ctrl+V**. También podés soltar la selección sobre la imagen remota. Kairos guarda ese punto para hacer clic allí antes de pegar. Mantené el destino abierto hasta que termine.
- Para recibir, copiá en el Explorador remoto con **Ctrl+C** o **Copiar**. Cuando la pestaña indique **Listo para pegar**, usá **Ctrl+V** en tu PC antes de cerrar la sesión. Si la selección supera los 1020 bytes de rutas, se ofrece la primera parte y se indica «selección parcial». Para enviar una lista de nombres que supere el límite, dividila en lotes o usá el gestor.
- La X de la franja de progreso cancela la copia directa. **Archivos** conserva el gestor de dos paneles. Ambos se turnan en la misma sesión. Cada pestaña gestiona su copia y la última descarga que termina escribe el portapapeles local compartido.
- El destino final lo resuelve Windows. Una confirmación de reemplazo o un error de permisos puede requerir atención en el Explorador. El pegado siempre usa **copiar**, incluso si el origen se marcó para cortar.

El hilo de archivos usa `clip_worker.inc` y `clipfiles.h`. Observa cambios de CF_HDROP desde la aceptación y evita reenviar sus propias escrituras. Conserva `%TEMP%\Kairos Remote\Portapapeles\<número aleatorio>` hasta cerrar la sesión. La limpieza omite enlaces y puede dejar archivos en uso. Se aplican los mismos límites de tamaño, cantidad y ruta que en 051 y 055. El texto mantiene el circuito de 037.

Para probar entre dos PC, verificá escritorio y carpetas en ambos sentidos, soltar con la imagen escalada, una carpeta con subcarpetas vacías, permisos denegados, espera con el gestor ocupado, dos pestañas, cancelación y compatibilidad con un equipo anterior.

## 058 · Confirmaciones y contraseña (Windows 0.8.5)

- **Confirmaciones con el diseño de Kairos** (`KairosAsk`, `kairosAsk` en `chat_ui.inc`, sobre el diálogo 230): «Cortar la conexión», «Cerrar la sesión de Windows», «Hay conexiones abiertas» al cerrar la ventana, «Salir» desde la bandeja y «Borrar la contraseña». Barra de título oscura, ícono, texto y botones Nébula; Esc cancela y Enter elige el botón principal.
- **Contraseña guardada para equipos fuera de la cuenta:** el relay marca la sesión pedida con contraseña (`Sesion.con_contrasena`) y el panel permite que la app técnica guarde esa contraseña si el equipo la aceptó en las últimas 12 horas, aunque el equipo no sea de su cuenta ni tenga permiso para cambiar equipos. No permite verla ni borrarla.
- **Soltar archivos:** si se sueltan fuera de la pantalla remota (por ejemplo sobre la barra), siguen como antes (gestor de archivos) en vez de descartarse.
