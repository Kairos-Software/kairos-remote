# Kairos Remote · Continuidad entre Claude y ChatGPT

**Vigente desde 013** · ID, registro y motor propios. Las reglas de trabajo están en [AGENTS.md](../AGENTS.md) (Claude las importa desde CLAUDE.md). Los requisitos, en [REQUISITOS.md](REQUISITOS.md).

## Estado actual (cada IA reemplaza esta sección al terminar)

**Actualizado:** entrada 058 · Claude (con ChatGPT/Codex) · 2027-01-01

**Novedad 058 (Windows 0.8.5):**
- **Copiar y pegar archivos directo** (Codex, función `FEATURE_CLIPFILES = 256`, ops FILE 21 a 24): Ctrl+C en el Explorador local y Ctrl+V en el visor los pega donde está el foco del equipo remoto; soltar archivos sobre la pantalla remota los pega en ese punto; Ctrl+C en el equipo remoto los deja «Listo para pegar» en la PC del técnico. Franja de progreso con cancelar debajo de la barra del visor. El gestor de archivos y el texto del portapapeles no cambian. Soltar fuera de la pantalla remota sigue como en 0.8.2.
- **Confirmaciones con el diseño de Kairos** (cortar la conexión, cerrar la sesión de Windows, conexiones abiertas al cerrar, salir desde la bandeja, borrar la contraseña).
- **Contraseña guardada para equipos fuera de la cuenta:** el relay marca la sesión pedida con contraseña (`Sesion.con_contrasena`) y el panel deja que la app técnica que entró así la guarde (12 h), sin poder verla ni borrarla.
- **Inicio:** «TU ID» y el número quedan juntos y centrados.


**Novedad 057 (Windows 0.8.4):** «Conectar» desde el chat usa la contraseña escrita en Inicio para ese ID; si no estaba escrita y el equipo tiene contraseña de acceso (el relay lo avisa al técnico verificado con el aviso «Entregado», a partir de lo que cada equipo informa en su señal: `Equipo.acceso_configurado`), la pide; si no tiene, espera a que el cliente acepte. Al apretar Conectar, el chat se oculta y vuelve anclado a la pestaña cuando el cliente acepta (o vuelve a mostrarse si la conexión no se concreta). En preparación para la 0.8.5: copiar y pegar archivos directo (Codex, entrada 058), confirmaciones con el diseño de Kairos y guardado de la contraseña de equipos fuera de la cuenta.


**Novedad 056 (Windows 0.8.3, correcciones de la 0.8.2 que reportó el propietario):**
- **Chat previo sin conexión:** no enviaba (el envío rechazaba los mensajes con el nombre del chat). Corregido.
- **Chat:** más compacto, barra de título oscura con el ícono de Kairos Remote y globo en la cabecera. En el técnico, el chat de la sesión queda anclado a la derecha del visor de su pestaña; el chat previo pasa a esa pestaña al conectarse.
- **Barra del asistido:** «Recibiendo Asistencia Técnica · Mostrar Opciones».
- **Contraseña de acceso en el panel:** se guarda cuando un técnico se conecta con contraseña y el equipo la acepta (las configuradas antes de la 0.8.1 no se pueden leer del equipo).
- **Registro de la asistencia** al terminar, con etiquetas rápidas y detalle; el panel suma «Historial de asistencias» en la ficha del equipo.
- **Pendiente (0.8.4, en curso):** copiar y pegar archivos directo con Ctrl+C / Ctrl+V y arrastrando al visor, en los dos sentidos, sin tocar el gestor de archivos.


**Novedad 055 (Windows 0.8.2):**
- **Gestor de archivos de dos paneles** (como AnyDesk, diseño Nébula): «Este equipo» y «Equipo remoto» con unidades, ruta, columnas ordenables, Cargar y Descargar directo a la carpeta elegida, nueva carpeta, renombrar, eliminar a la Papelera, arrastrar, conflictos (reemplazar, omitir, mantener ambos) y cola con progreso. El equipo asistido no abre ninguna ventana. Función `FEATURE_FILEMANAGER = 64`; con equipos anteriores sigue el envío de 051.
- **Ajustes del equipo remoto** desde la barra de la sesión (función 128, trama 18): General, Seguridad, Pantalla, Privacidad, Apariencia y Acerca de. **Decisión del propietario:** también los sensibles (inicio con Windows, Seguridad, Privacidad, «Solo actualizar a mano» y la contraseña de acceso, con la operación ACCESS) se cambian sin aviso en el asistido, siempre con permiso de control; cada cambio queda en Sesiones del panel (`Sesion.ajustes_remotos`, sin valores). Cuenta queda afuera.
- **Chat nuevo** con burbujas y colores de Kairos, que se abre solo en ambos lados, y **chat antes de conectar** por ID (trama 19, capacidad de HELLO 2): la ventana del cliente aparece encima de todo y vuelve cada 5 minutos hasta que responda; nunca impide conectar.
- **Nombre en el chat** (pedido del propietario): Ajustes → Privacidad → «Nombre en el chat». El cliente ve solo ese nombre con una marca de verificado, que pone el relay únicamente si la app del técnico tiene iniciada la sesión de un usuario activo del panel; si no, la cabecera dice «SIN VERIFICAR · ID».


**Novedad 054 (Windows 0.8.1, Android 0.5.1, panel):**
- **Ficha del equipo:** sistema operativo, arquitectura del sistema, versión de Kairos Remote, número de serie y de parte (SMBIOS en Windows; se descartan textos de relleno como «Default string»), Microsoft Office e «Inicia con Windows / con el teléfono». El formulario propone serie y parte informadas sin pisar las cargadas a mano (migración `dispositivos.0014_inventario_ampliado`).
- **Contraseñas en el panel:** todo campo de contraseña (también el ingreso) tiene un ojo para ver lo escrito (`static/panel/ver-clave.js`). La contraseña de «Acceso sin confirmación» que se configura en la app (Windows y Android) se guarda cifrada en el panel (`POST /api/v1/equipo/clave-acceso`) y se ve en la ficha con el permiso «Ver contraseñas». Las configuradas antes de esta versión hay que volver a escribirlas una vez.
- **Actualizaciones:** Windows y Android buscan cada 6 h solo sin sesión (si hay, reintentan cada 10 min). Android instala con `PackageInstaller`: sin preguntar desde Android 12 cuando la app ya es la instaladora; si no, notificación «Tocá para instalar». Windows suma «Buscar actualizaciones» al menú de la bandeja, con el resultado en un globo.
- **Historial de versiones** con fecha y hora en Ajustes → Acerca de (Windows y Android).
- **Descargas** muestra «Actualizada el dd/mm/aaaa a las hh:mm» en cada paquete.
- **Etapa siguiente (055, pedida y acordada):** gestor de archivos de dos paneles como AnyDesk con el diseño de Kairos; ajustes del equipo remoto desde la barra de la sesión (sin que el otro vea nada; Cuenta queda afuera); chat nuevo con burbujas que se abre solo en ambos lados; chat antes de conectar por ID, con la ventana encima de todo cada 5 minutos hasta que respondan, sin impedir conectar. Después: portapapeles directo y archivos por portapapeles.


**Novedad 053 (Windows 0.8.0):**
- **Varias conexiones a la vez:** técnico de varios equipos, en cadena (A→B→C) y un equipo asistido por varios técnicos. Tope de 16 por equipo; no se abren dos sesiones del mismo técnico al mismo equipo. Cada sesión tiene sus permisos, chat, archivos, monitor, privacidad y nota; cortar una no afecta a las otras.
- **Pestañas dentro de la ventana principal:** «Inicio» fija y una por equipo (alias, nombre o ID; punto de estado; X). La sesión terminada queda en su pestaña con el motivo, «Reconectar» y «Cerrar pestaña». Ctrl+Tab, Ctrl+W y clic medio fuera del visor. Cerrar la ventana con conexiones abiertas ofrece cortarlas, seguir en la bandeja o cancelar.
- **Barra del asistido:** una fila por técnico, con Chat, Archivos y Cortar, más «Cortar todas».
- **Compatibilidad:** HELLO campo 4 `capabilities` (`KR_CAP_MULTI_SESSION = 1`). El relay solo abre varias sesiones a quien lo anuncia; Windows 0.7.0 o anterior y Android 0.5.0 siguen con una sesión y el «ocupado» de siempre. SESSION_ACCEPT campo 5 lleva el nombre del equipo aceptado, solo después del consentimiento y solo al técnico multisesión.
- **Etapas que siguen (lista del propietario):** 0.8.1 portapapeles directo de texto e imágenes; 0.8.2 gestor de archivos de dos paneles; 0.8.3 copiar y pegar archivos con el portapapeles. Después, la etapa C (servicio de Windows).


**Novedad 052 (Windows 0.7.0, etapa B):**
- **Varios monitores:** el asistido manda su lista de pantallas y el técnico elige «Pantalla 1 / 2 / … / Todas». La captura, el control (`MOUSEEVENTF_VIRTUALDESK`) y el puntero siguen al monitor elegido. Con un monitor, todo igual que antes.
- **Modo privacidad** (con permiso de control):
  - pantalla negra excluida de la captura (`WDA_EXCLUDEFROMCAPTURE`, Windows 10 2004 o posterior; si no, «no disponible»);
  - bloqueo del teclado y el mouse locales con ganchos de bajo nivel, sin bloquear lo inyectado ni Ctrl+Alt+Supr;
  - se apaga sola a los 5 s sin datos del técnico;
  - opción «Permitir modo privacidad» en Ajustes → Privacidad, activada por omisión.
- **Bloquear y cerrar la sesión de Windows** desde la barra del técnico (cerrar sesión pide confirmación).
- **Compatibilidad:** funciones 8, 16 y 32 y tramas 15 a 17, negociadas. Las apps anteriores siguen igual.


**Novedad 051 (Windows 0.6.0 y panel):**
- **Panel con alcance por usuario:** un administrador (superusuario o rol Administrador) ve todo. Los demás ven solo los equipos agregados a su cuenta, los clientes que crearon y las sesiones de sus equipos (`dispositivos/alcance.py`). Los clientes existentes quedaron sin dueño: un administrador se lo asigna en Clientes → editar.
- **Windows 0.6.0, etapa A de las herramientas:**
  - transferir archivos en los dos sentidos (arrastrar y soltar, botón «Archivos» y «Enviar archivo»), con permiso propio y SHA-256 verificado;
  - chat dentro de la sesión;
  - nota al terminar, guardada en Sesiones del panel;
  - «Cerrar sesión» en Mis equipos.
- **VPS:** después del reinicio del 29/12, firewalld bloqueaba el 8443. Ya está en su configuración permanente (despliegue/README.md).
- **Etapas que siguen:**
  - B: varios monitores, modo privacidad, bloquear y cerrar sesión desde la barra;
  - C: servicio de Windows (inicio de sesión, ventanas de permisos de administrador, Ctrl+Alt+Supr, reinicio y reconexión);
  - D: conexión directa en la misma red y P2P.


**Novedad 050 (Windows 0.5.7, Android 0.5.0):**
- **Windows sigue disponible al cerrar, como AnyDesk o TeamViewer:**
  - ícono permanente en la bandeja, con el ID;
  - la X oculta la ventana y el equipo sigue conectado al relay;
  - menú del ícono con Abrir, Copiar mi ID y Salir (pide confirmar si hay una sesión en curso);
  - opción «Seguir disponible al cerrar» en Ajustes → Seguridad, activada por omisión.
- **Android al nivel de Windows:**
  - espera en segundo plano activada por omisión, con notificación fija (estado e ID) y los botones Abrir y Salir;
  - fluidez como Windows: VIDEO_ACK, CURSOR, ventana de 2 a 8 cuadros, tasa adaptable y barra con resolución, Mbps y FPS;
  - Mis equipos, con «Agregar este equipo a mi cuenta» y agregar otros por ID;
  - Buscar actualizaciones, a mano y cada 6 h, con SHA-256 verificado; Android pide confirmar la instalación.
- **API:** `/api/v1/actualizacion` acepta `{"arquitectura": "android"}`.
- **Herramientas para probar Android por USB:**
  - `adb`, JDK 17 y Gradle 9.9.4 en el PATH del usuario, para el propietario y para Codex;
  - `scripts\android-usb.ps1` y `scripts\Probar Android por USB.cmd`.


**Novedad 049 (panel web):**
- **Crear, modificar y eliminar** desde el panel:
  - usuarios y roles (eliminación nueva, con ventana de confirmación);
  - clientes (botón Eliminar también en la edición);
  - equipos: eliminación desde la ficha y cuenta a la que está agregado, en la ficha o por lote;
  - borradores de Versiones;
  - nombre, apellido y correo en Mi cuenta.
- **Reglas:** nadie se elimina a sí mismo; no se puede eliminar al último superusuario activo; un rol propio no se elimina si con eso se pierde el acceso a Usuarios o Roles. Permisos nuevos «Eliminar usuarios» y «Eliminar roles» para Administrador (migración `dispositivos.0012_permisos_eliminar`).
- **Diseño «Órbita»:** menú y cabecera flotantes de vidrio, bordes en degradado, aurora cian y violeta, indicadores con halo, ventanas de confirmación propias y ruta en la cabecera. Ver diseno_kairos_remote/GUIA-INTERFAZ.md (049).

**Antecedentes de las aplicaciones y del despliegue**

**Novedad 048 (Windows 0.5.6):**
- **Imagen nítida y fluida.** Se encontraron y corrigieron las causas del pixelado, también en la misma red:
  - el visor tardaba ~29 ms en achicar cada cuadro (HALFTONE) y ahora ~4,6 ms con un escalador propio;
  - la tasa ya no se derrumba: sigue el retardo y lo que la red entrega (`flujo.h`);
  - la resolución ya no baja al 50 % (solo se achican las pantallas 4K);
  - sin fotogramas clave periódicos;
  - el refinamiento de la pantalla quieta deja el texto nítido aunque la tasa sea baja: error medio de 7,98 a 2,02;
  - el cursor de texto que titila ya no impide refinar.
- **El visor muestra lo que llega:** resolución, Mbps y FPS en la barra.
- **Cuenta:** iniciar sesión en la app ya no agrega el equipo a la cuenta. «Mis equipos» muestra solo los agregados. Hay un botón «Agregar este equipo a mi cuenta» en Mis equipos y en Ajustes → Cuenta, y «Agregar» junto al buscador. La migración `dispositivos.0011` dejó los equipos de producción sin agregar.
- **Ventana principal más liviana (Codex):** Inicio se dibuja en 13 ms (antes 86) y pasar el mouse por un botón cuesta 1,6 ms (antes 82).

**Novedad 047 (Windows 0.5.5):**
- **Actualización automática:** la app instalada busca versión nueva a los 90 s y cada 6 h, la descarga con su token, verifica el SHA-256 y se reinicia cuando no hay sesión. En Ajustes → Acerca de están «Comprobar ahora» y «Solo actualizar a mano».
- **FPS «Automático · hasta 60»:** 60 con actividad de mouse o teclado y 15 en reposo. El codificador mide el tiempo real de cada cuadro.
- **Panel personalizable por rol:** qué secciones ve cada rol y los textos de cada sección. «Versiones» y la administración quedan solo para el rol Administrador.

**Novedad 046 (Windows 0.5.4):** resolución dinámica. Con una red lenta, el equipo asistido achica la imagen al 75 % o al 50 % antes de codificarla, en lugar de mandar la completa con bloques, y la vuelve a subir cuando la red se recupera.

**Novedad 045 (Windows 0.5.3):**
- **«Mis equipos»:** cada usuario ve lo suyo; un administrador ve todos si lo pide, con usuario y cliente. Se puede agregar un equipo por ID.
- **Imagen:** cuadros de refinamiento con la pantalla quieta, codificador de mejor calidad y más tasa por nivel.
- **Visor a pantalla completa** con F11 o con un botón.
- **Aviso del asistido:** botón «Ocultar» y se achica solo a los 5 s.
- **Ajustes:** «Aplicar cambios» y «Nombre de este equipo».

**Novedad 044 (Windows 0.5.2, Android 0.4.3):**
- **Imagen:** ya no se pixela. Se volvió al escalado suave y la ventana de flujo depende de la latencia (220 ms, hasta 8 cuadros).
- **60 FPS** en Windows y Android.
- **Escribir el ID** ya no se traba: solo se redibuja la tarjeta.
- **Portapapeles:** lo copiado antes de conectarse se envía al empezar la sesión.
- **«Mis equipos»:** con el permiso del panel muestra todos los equipos, con «Vinculado» o «Vincular».

**Novedad 043:** Descargas informa «Windows 7 SP1 o posterior» en las tarjetas de 32 y de 64 bits, por pedido del propietario. Los `.exe` siguen compilándose con los presets vista-*, así que también funcionan en Vista SP2 (requisito vigente, sin cambios).


**Novedad 042: eliminar equipos, actualizar la app instalada, «Mis equipos» y batería (Windows 0.5.1, Android 0.4.2).**
- **Panel:**
  - eliminar un equipo borra también su historial de sesiones y deja el ID libre (antes fallaba en silencio);
  - aviso visible al copiar un ID;
  - batería, cargador y «en línea hace…» en el listado y la ficha;
  - Android se muestra como «Android 16».
- **API** `POST /api/v1/equipos` y `/api/v1/equipos/clave`: los equipos de la cuenta vinculada y su contraseña de acceso remoto, con permisos y registro.
- **Windows 0.5.1:**
  - un `.exe` más nuevo **actualiza la copia instalada**, también si está abierta; antes abría la vieja y se cerraba;
  - la abierta se reinicia en la nueva cuando no hay sesión;
  - página **«Mis equipos»** con inicio de sesión, estado, ID, copiar, conectar con doble clic, contraseña con ojo, batería y tiempo en línea;
  - pegar el ID con Ctrl+V o clic derecho.
- **Android 0.4.2:** informa la batería. Todavía no tiene «Mis equipos».
- **En producción** desde el 2026-12-29 (9be1045): panel, relay, `.exe` 0.5.1 y APK 0.4.2.

**Novedad 041: fluidez (punto 1 de la lista del propietario), Windows 0.5.0 y relay.**
- **Puntero aparte:** entre apps 0.5.0 el puntero ya no viaja dentro de la imagen. El técnico ve el suyo con la forma del remoto, sin atraso.
- **Sin atraso acumulado:** el equipo asistido envía como mucho 2 cuadros sin confirmación (VIDEO_ACK). Si la red no da abasto, baja la tasa de bits sola.
- **Relay:** guarda como mucho 768 KiB de video por técnico (antes 3 MiB, unos 6 s).
- **VP8:** búfer de tiempo real y fotogramas clave más livianos.
- **Visor:** escala rápido mientras la imagen cambia y suavizado cuando se queda quieta.
- **Compatibilidad:** las apps 0.4.x (Windows y Android) siguen funcionando con el modo anterior. Android todavía no tiene el flujo nuevo: es la próxima parte del punto 1.
- **En producción** desde el 2026-12-29: relay nuevo y `.exe` 0.5.0 en Descargas.
- **Requisito:** el propietario recordó que Windows debe funcionar desde 7 SP1. Ya está incluido, porque el requisito vigente es Vista SP2 a 11; se siguió probando con los presets vista-* y win7-*.

**Novedad 040: Android en dos APK, firmados con la clave de producción «Grupo Kairos».**
- **La app** (`KairosRemote-android.apk`) ya no tiene accesibilidad, para que Play Protect no la bloquee.
- **El complemento** `KairosRemote-control-android.apk` trae la accesibilidad (que la PC toque el teléfono).
- **Clave de firma:** está en `%LOCALAPPDATA%\KairosRemote\firma`, con la contraseña cifrada con DPAPI: **respaldarla**.
- **Windows sin firmar:** el `.exe` sigue sin firma hasta que el propietario compre un certificado de firma de código.
- **En producción** desde el 2026-12-29 (commit 6d29d86): Descargas ofrece los dos APK 0.4.1, con el hash verificado en línea.

**Etapa: versión 0.4.0 (entrada 039).**
- **Sesiones** en todos los sentidos (Windows ↔ Windows, Windows ↔ Android 10+, Android ↔ Android), con control, portapapeles y contraseña de acceso.
- **Windows:**
  - un solo `.exe` portable que ofrece instalarse al cerrarlo;
  - instalación por usuario sin pedir administrador, también durante una sesión, desde Ajustes;
  - Iniciar con Windows;
  - Ajustes y acceso sin confirmación rediseñados;
  - inicio de sesión con una cuenta del panel;
  - video en tiempo real hasta 30 FPS (DXGI en Windows 8+, GDI en Vista y 7).
- **Android:** cuenta, portapapeles automático en el visor y codificador en tiempo real.
- **Panel:**
  - selección múltiple en Equipos y Clientes;
  - clientes con datos completos y número aleatorio;
  - ficha del equipo con tipo, marca, modelo, serie, parte y contraseñas cifradas con ojo, que exigen permiso y quedan registradas;
  - vincular equipos a cuentas;
  - Descargas rediseñada.

**Publicación:** el panel y el relay están en la VPS (despliegue/README.md). Para actualizar: push a `main`, después el paso 2 de la guía, y Descargas con los `.exe`.

**Trabajo con dos IA:** Claude coordina y lanza a ChatGPT/Codex con `codex exec` en segundo plano, con archivos disjuntos.
- Codex no hace commits; Claude revisa y prueba fuera del sandbox.
- En la entrada 039, Codex agotó su cuota al final de la parte de Windows y Claude completó la verificación.

**Funciona y está probado** (corridas separadas, ver la entrada 039):
- 145 pruebas Django;
- 28 pruebas Kotlin y 10 de punta a punta del cliente Android contra el relay;
- el motor y la app de Windows en los 4 presets: 9 de 9 pruebas y compatibles con Vista y 7.

**No existe todavía:**
- «Mis equipos» en Android;
- flujo nuevo (acuse y puntero aparte) en Android;
- transporte UDP y conexión directa P2P: etapa aparte, después de los puntos de la lista del propietario;
- servicio de Windows (pantalla de inicio de sesión, UAC y arranque antes de iniciar sesión);
- Conscrypt (sesiones en Android 7 a 9);
- archivos;
- cifrado de punta a punta;
- firma digital del `.exe`.

**Sin probar:**
- en equipos reales: la interfaz nueva de Windows (Codex la probó con una prueba de diseño en 4 tamaños; Claude no la vio en pantalla), la instalación y el inicio con Windows, el portapapeles entre dos PC, Android asistido en un teléfono y los FPS en red real;
- Vista y 7 reales.

**VPS:** SSH como root con la clave `C:\Users\grupokairos\.ssh\kairos_remote_vps`. Aloja otros servicios: solo se toca Kairos Remote. `KAIROS_CLAVE_SECRETOS` está en `.env.produccion`: **sin ella no se leen las contraseñas guardadas**.

**Decisiones vigentes:**
- Win32 C++ (GDI+), Django + PostgreSQL, v141_xp y TLS 1.3 propio.
- Diseño «Nébula».
- Relay en Python en el puerto 8443.
- Contraseña de acceso por equipo.
- Android asistido con confirmación del sistema.
- Contraseñas de equipos en el panel, cifradas y visibles solo con permiso (039).
- Instalación por usuario sin elevación (039).

**Próximo paso:**
1. Que el propietario pruebe la 0.8.5 entre dos PC: copiar y pegar archivos en los dos sentidos, soltar sobre la pantalla remota, confirmaciones nuevas, contraseña guardada al conectarse, Conectar desde el chat y el chat anclado a la pestaña. Que el propietario pruebe Windows 0.8.0 con dos o tres PC (pestañas, varias conexiones, cadena A→B→C, dos técnicos en un equipo) y 0.7.0 (archivos, chat, nota, monitores, privacidad, bloquear y cerrar sesión), asigne dueño a los clientes existentes y pruebe Android 0.5.0 en su celular por USB (`scripts\Probar Android por USB.cmd`): espera al cerrar, Salir, fluidez, Mis equipos y Buscar actualizaciones. También Windows 0.5.7 (bandeja al cerrar) y el panel nuevo.
2. Que el propietario pruebe la 0.5.6 con dos PC y pase una captura de la barra del visor (resolución, Mbps y FPS). Si con eso todavía no alcanza, el paso siguiente es la conexión directa en la misma red (LAN) y después UDP.
3. Llevar el flujo a Android (VIDEO_ACK, CURSOR, codificador por hardware) y seguir la lista del propietario (entrada 041):
   - portapapeles de texto y archivos;
   - aviso al copiar el ID en el panel;
   - pegar el ID en las apps;
   - firma de Windows;
   - control y fluidez en Android;
   - equipos duplicados.

**Entorno del panel en la PC de desarrollo (entrada 030):**
- `scripts\pg_local.py iniciar`;
- `manage.py runserver 127.0.0.1:8770`;
- `manage.py relay`;
- `cryptography` está instalada en `panel-venv`.

**Para retomar:** AGENTS.md → «Cómo retomar el trabajo».
## Encargo
Nueva aplicación de asistencia remota. Avanzar por etapas con el usuario. KAIROS SOPORTE es solo referencia. Imagenes contiene los originales. Hay una VPS operativa según el usuario. Mantener las pruebas locales separadas de producción.

## 001 · ChatGPT / Codex · Exploración e identidad
- Revisados README.md y clients/windows/rustdesk/KAIROS-CHANGES.md bajo KAIROS SOPORTE/kairos-soporte-remoto. Documentan panel Django/PostgreSQL, cliente Windows RustDesk 1.5.3 con Flutter/Rust y actualizaciones firmadas. No se ejecutó el sistema anterior ni se comprobó la VPS. La arquitectura nueva sigue abierta.
- Revisados GrupoKairos.png y los tres JPEG. El primero destaca equipos, el segundo seguridad, el tercero combina K y soporte. Propuesta pendiente de aprobación en Diseno/Identidad.html. Incluye boceto SVG, paleta, tipografía y ejemplo estático con código ficticio. Los botones son ilustrativos. No hay servicio remoto.
- Creados AGENTS.md y CLAUDE.md. Claude Code no estaba disponible en PATH. No hubo revisión de Claude.
- Próximo paso para Claude o ChatGPT: revisar con el usuario la referencia 03, la K a tamaño pequeño y el fondo oscuro. Registrar su elección antes de finalizar el logo y exportar SVG, PNG e ICO. Después diseñar solicitud, consentimiento explícito, sesión visible y desconexión. Más adelante decidir plataformas, motor y compatibilidad con VPS, y probar en entorno aislado.

## 002 · ChatGPT / Codex · Propuestas de logo
El usuario eligió KairosRemote (3).jpeg como base. Diseno/Propuestas.png contiene tres opciones con vistas de icono grande y pequeño, revisadas visualmente. De arriba abajo, aro multicolor, flechas y monitor. Pendiente elegir diseño antes de preparar archivos finales y probarlos en Windows.

## 003 · Codex · Marca
Usuario eligió propuesta 1. Se redibujó en vectores con Montserrat ExtraBold Italic en curvas y degradados ajustados. Diseno/Marca contiene Logo e Icono en SVG, PNG e ICO. Diseno/KairosRemote-Marca.zip reúne los seis. Vista-Marca.png muestra el conjunto. SVG son los originales editables. Usar Icono.ico en Windows y Logo.svg sobre oscuro. Verificados formatos y resoluciones, pendiente prueba integrada cuando exista la aplicación. Próximo paso revisar la marca con el usuario y diseñar la pantalla principal.

## 004 · Codex · Ventana principal
Diseno/Ventanas/ contiene tres maquetas estáticas HTML y PNG de 960 × 600 con el logo elegido e iconos Lucide. 1 doble panel, 2 código destacado, 3 panel del técnico. Revisadas en Edge. Estado y datos simulados. Pendiente elección del usuario antes de desarrollar.

## 005 · Codex · Combinación 1 + 3
Diseno/Ventanas/4.html y 4.png combinan menú lateral, paneles y recientes. Maqueta estática revisada en Edge a 1080 × 666. Pendiente validación visual del usuario. Consultar y actualizar VPS-Y-COMPATIBILIDAD.md al recibir datos de la VPS. Objetivos Windows 7+ y Android 7+ en ambas direcciones y entre equipos del mismo sistema. Sin pruebas de conexión ni cambios en servidor.

## 006 · Codex · Diseño aprobado y VPS
El usuario eligió la propuesta 4 (Diseno/Ventanas/4.html) como base. VPS-Y-COMPATIBILIDAD.md contiene la ficha de la captura y escenarios de transferencia, sin acceso al servidor. Próximo paso de diseño: trabajar sobre 4. Antes de fijar capacidad, verificar tráfico facturado y realizar pruebas con dispositivos reales.

## 007 · Codex · Primera demo interactiva
Kairos Remote.cmd abre App/index.html en Edge en modo aplicación. App/app.js gestiona la interfaz y localStorage, symbols.js incorpora los SVG de App/icons. Diseño 4 actualizado con paneles iluminados y navegación. Vista en Diseno/Ventanas/Inicio.png. Pruebas en Edge de navegación, renovación, botón copiar, solicitudes simuladas, favoritos, ajuste persistente y ayuda. Lanzador verificado. Sin red, sin VPS, sin cliente nativo ni pruebas en Windows 7 o Android. Códigos ficticios. Esperar comentarios de uso antes de avanzar.

## 008 · Codex · Ajustes y apertura maximizada
Kairos Remote.cmd usa /max y --start-maximized. Apertura comprobada en Edge mediante IsZoomed. App/settings.js y settings.css integrados con index.html y app.js. Guardado local de densidad, acento, animaciones, ocultar código, renovación al terminar y registro de recientes. Restablecer conserva equipos. Pruebas en Edge de navegación sin desborde horizontal a 320, 390, 820, 1024 y 1366 px, persistencia, ocultación, renovación y restablecimiento. Capturas Diseno/Ventanas/Ajustes1366.png y Ajustes390.png. Móvil simulado, sin Android real. Pendiente valorar ajustes de permisos y calidad para el futuro motor.

## 009 · Codex · Adaptación de la ventana maximizada
El usuario pide conservar siempre esta guía. Actualizarla al finalizar cada intervención. El lanzador ya maximizaba, pero el contenido excedía la altura en 83 px en Inicio y 94 en Ajustes a 1366 × 695. El límite de 1250 px de main dejaba márgenes en pantallas anchas. App/index.html carga App/viewport.css al final para usar todo el ancho disponible, descontar la cabecera y distribuir el alto con flex y medidas fluidas. No ocultar desbordamientos. Ver Diseno/Ventanas/Inicio-maximizado.png y Ajustes-maximizado.png.
Prueba repetible para Claude: abrir Kairos Remote.cmd y revisar Inicio, Recientes, Favoritos y Ajustes. Con datos iniciales, comparar document.documentElement.scrollHeight/scrollWidth con innerHeight/innerWidth en Edge. Sin exceso en 1366×695, 1280×640, 1024×600, 850×550, 1101×662, 1536×780 y 1920×1010. En 320×640 hay desplazamiento vertical intencional, sin exceso horizontal. Listas largas pueden requerir desplazamiento. No se cambió el motor ni la VPS.

## 010 · Codex · Categorías y códigos de prueba
App/settings.js contiene diez categorías con controles, previsualizaciones y guardado local. App/viewport.css adapta los paneles. App/icons y symbols.js incluyen nuevos iconos Lucide. App/index.html carga codes.js antes de app.js. Inicio, idioma (saludo solamente), bandeja, seguridad, pantalla, audio salvo tonos, red, transferencias y actualizaciones son simulaciones. Versión 0.1.0 ilustrativa. Sin VPS ni cambios en Windows.
App/codes.js usa crypto.getRandomValues con rechazo para 9 dígitos, excluye equipos guardados y últimos 10000 códigos del perfil. No garantiza unicidad entre instancias ni dispositivos. Futuro: reservar en servidor mediante inserción atómica con restricción UNIQUE y reintento de colisiones, expirar e invalidar códigos, separar identificación de autorización y no usar códigos temporales como identificador permanente de favoritos.
Pruebas Edge aislado: 10 categorías y vistas previas antes y después de cambiar opciones, persistencia tras recarga, 200 códigos distintos, 6 tamaños de 320 a 1920 px. Capturas Diseno/Ventanas/Categoria2.png y Categoria6.png. Revisar con usuario antes de integrar servicios reales.

## 011 · Codex · Registro SQLite e interfaz
Leer Registro/README.md y Diseno/GUIA-INTERFAZ.md (23 capturas). Kairos Remote.cmd llama a Registro/registry.py y schema.sql. App/codes.js, app.js y settings.js separan el código permanente de la invitación simulada. Abrir por el CMD, no por index.html. Se optó por instalación por perfil de Windows. Datos fuera del proyecto en %LOCALAPPDATA%\KairosRemote. No copiar ni eliminar bases. Solo unicidad dentro de un registro compartido, sin despliegue VPS.
Pruebas: python -B Registro/test_registry.py, cuatro exitosas, 100 instalaciones y 300 operaciones con 12 trabajadores, colisión forzada, baja y reinicio. Edge aislado verificó persistencia y renovación de invitación. Lanzador abierto en Windows. Próximo paso: servicio central autenticado y prueba entre equipos. Mantener guía al cerrar cada intervención.

## 012 · Codex · Inventario unificado y orden de trabajo
El usuario pidió cruzar el ejemplo completo con la demo y las capturas antes de programar por partes. Consultar PLAN-INTEGRACION.md, 28 grupos en ocho etapas, fuentes y criterios de aceptación. Revisión estática del proyecto anterior sin ejecutarlo, copiar código, tocar datos ni modificar la VPS. El ID del motor anterior, la identidad interna, el código público y la invitación son conceptos separados. No asumir que hay un motor elegido. Primer bloque sugerido: registro central de pruebas y asociación de identidad. Se ejecutó python -B Registro/test_registry.py en el proyecto nuevo, cuatro pruebas correctas. Se enlazó el plan en AGENTS.md y CLAUDE.md. Actualizar el inventario y esta guía tras cada entrega.

## 013 · Codex · Decisión definitiva del propietario
Kairos Remote será independiente. La referencia se consultó solo para comprender funciones. Se descarta integrar RustDesk, usar IDs ajenos o asociarlos al código de Kairos. Conservar el registro propio y la propuesta 4. El ID fijo y la invitación son distintos.
Actualizados CLAUDE.md, AGENTS.md, PLAN-INTEGRACION.md, Registro/README.md, Diseno/GUIA-INTERFAZ.md, VPS-Y-COMPATIBILIDAD.md y esta bitácora. No se modificaron aplicación, datos, referencia ni VPS. Las cuatro pruebas locales del registro pasaron. Falta la unicidad global y el motor propio. Claude continúa en la etapa 01 según CLAUDE.md. Revisar recursos y licencias antes de distribuir. No se ha realizado una auditoría legal.

## 014 · Codex · Etapa 01 PostgreSQL en laboratorio
Registro/Central contiene SQL, API local, cliente, lanzador Node y prueba de integración. Kairos Registro Central.cmd y App/codes.js muestran el ID del laboratorio. SQLite y su lanzador conservados. Ver Registro/Central/README.md para reproducir, límites y próximos pasos. Actualizados PLAN-INTEGRACION.md, Registro/README.md, CLAUDE.md y AGENTS.md.
Pruebas: npm.cmd test con 300 solicitudes HTTP para 100 instalaciones simuladas, reintentos acotados tras ECONNREFUSED en ráfaga, colisiones forzadas, 401/403/503, baja, resolución y reinicio. Dos ejecuciones --check y el CMD recuperaron el mismo número. Edge aislado mostró ambos estados a 1366 × 695. Cuatro pruebas SQLite correctas. No se midió capacidad de sesiones remotas. Sin acceso a VPS ni pruebas entre equipos físicos. Próximo paso: separar roles y servicio antes de una prueba central compartida. No copiar secretos ni IDs del laboratorio a producción.

## 015 · Claude · Git y tecnología
Repositorio git en la raíz, rama main, commit inicial 37cca9f con el estado de la entrada 014. .gitignore excluye la carpeta de referencia KAIROS SOPORTE (tiene su propio git y no se distribuye), node_modules, bases, secretos y logs. Se verificó que el commit no contiene secretos. Sin remoto configurado.
El propietario fijó como obligatorios Windows 7 SP1+ y Android 7+. DECISION-TECNOLOGIA.md propone núcleo C++17 compartido (MSVC x86/x64 y NDK API 24), interfaz WPF sobre .NET Framework 4.8 en Windows y Kotlin + Compose en Android, TLS 1.3 con Mbed TLS, libsodium, Protocol Buffers (nanopb), VP8 con libvpx, captura GDI/DXGI, servicio Windows, MediaProjection + AccessibilityService y servidor Node + PostgreSQL. La demo HTML queda como especificación visual. El stack está pendiente de aprobación.
Pruebas: las 4 del registro SQLite y npm test del registro central se ejecutaron correctamente antes del commit. No se escribió código del motor. En esta PC faltan Visual Studio/Build Tools, CMake y Android SDK/NDK. Para validar hacen falta una VM de Windows 7 SP1 de 32 y 64 bits y un Android 7.
Próximo paso: con el stack aprobado, instalar las herramientas y empezar el hito de la sección 4 (sesión solo ver de Windows 7 a Windows 10 vía relay de pruebas). La etapa 01 (roles y servicio del registro) sigue pendiente y se puede hacer en paralelo, porque el servidor no depende de Windows 7.

## 016 · Claude · Stack aprobado y esqueleto del motor
El propietario aprobó el stack de DECISION-TECNOLOGIA.md. Se fija VS 2022 Build Tools (MSVC v143): las herramientas de VS 2026 (MSVC 14.50) ya no compilan para Windows 7 y CMake se detiene si las detecta.
Archivos nuevos:
- Herramientas/instalar-buildtools.ps1: instala con winget en D:\BuildTools\VS2022 el C++ x86/x64, CMake, el SDK y .NET 4.8. Pide al usuario aceptar la licencia.
- Herramientas/verificar-win7.ps1: comprueba el subsistema 6.01 y que no haya DLL ausentes en Windows 7.
- Motor/: API C (include/kairos/kairos.h), encuadre del protocolo (src/frame.cpp y PROTOCOLO.md), captura GDI (src/capture_gdi.cpp), pruebas, CMakeLists.txt y CMakePresets.json (win7-x64 y win7-x86).
Pruebas: el código del motor todavía NO está compilado ni probado. La instalación de Build Tools quedó iniciada y espera que el usuario acepte la licencia en la terminal. En la PC solo había una carpeta vacía de Visual Studio 18.
Próximo paso: terminada la instalación, compilar y probar los presets win7-x64 y win7-x86, ejecutar verificar-win7.ps1, registrar los resultados y luego integrar Mbed TLS, libvpx y nanopb con versiones fijadas y licencias registradas.

## 017 · Claude · Motor compilado y verificado para Windows 7
El usuario aceptó la licencia e instaló Visual Studio 2022 Build Tools 17.14 (MSVC 14.44.35207, CMake 3.31.6) en D:\BuildTools\VS2022. winget devolvió código 0.
Pruebas reales en esta PC (Windows 10 LTSC 2021):
- Presets win7-x64 y win7-x86: compilación con /W4 /WX sin advertencias. ctest 100 % en ambos. Captura GDI real de 1366x768 en x64 y x86.
- verificar-win7.ps1 sobre kairos_core.dll y kairos_tests.exe en x64 y x86: subsistema 6.01, dependencias solo de KERNEL32, USER32 y GDI32 (sin redistribuible ni UCRT) y ninguna función de Windows 8+ entre 74 y 82 importaciones por archivo.
Corregido verificar-win7.ps1: separa la lista por comas al llamarse con -File y además revisa las funciones importadas.
Límites: no se ejecutó en un Windows 7 real. La lista de funciones de Windows 8+ cubre casos habituales, no todas. Todavía no hay red, TLS, VP8 ni sesión.
Próximo paso: ejecutar Motor\build\win7-x86\Release\kairos_tests.exe (junto a su DLL) en una VM con Windows 7 SP1. Después, integrar Mbed TLS, libvpx y nanopb con versiones y hashes fijados y licencias registradas, y avanzar al hito 1 (solo ver, de Windows 7 a Windows 10 vía relay de pruebas).

## 018 · Claude · Mbed TLS integrado: cliente TLS 1.3 con clave fijada
El usuario autorizó descargar las fuentes oficiales de Mbed TLS, libvpx y nanopb.
- Mbed TLS 4.1.2: la rama 4.1 es LTS hasta marzo de 2029 (la 3.6 termina en marzo de 2027). Hash igual al publicado.
- nanopb 0.4.9.3: hash igual al publicado.
- libvpx 1.17.0: hash calculado, porque el proyecto no publica uno.
Todo queda registrado en Motor/DEPENDENCIAS.md.
Mbed TLS entra por FetchContent con URL y SHA-256 fijados, CRT estático y _WIN32_WINNT=0x0601 global.
Motor/src/tls.cpp es un cliente TLS 1.3 (solo 1.3) que acepta únicamente la clave pública del servidor cuyo SHA-256 está fijado. No consulta autoridades certificadoras ni el almacén de Windows 7.
Hallazgo: con VERIFY_OPTIONAL, Mbed TLS convierte CERT_VERIFY_FAILED en éxito. Por eso el callback devuelve un error fatal y la clave se comprueba otra vez al terminar el handshake.
Pruebas reales:
- ctest en x64 y x86: 2 de 2 suites (núcleo y TLS) con servidor válido, impostor, solo TLS 1.2, fallo de transporte y argumentos.
- Prueba de mutación: con el callback anulado, la segunda comprobación siguió rechazando al impostor. Con ambas anuladas, la prueba falló como corresponde. Se restauró el original.
- verificar-win7.ps1: subsistema 6.01. Mbed TLS solo agrega BCryptGenRandom e inet_pton (Vista+).
Claves de prueba autofirmadas en Motor/tests/claves_prueba.h (pruebas.kairos.invalid), nunca para un servicio.
Límites: sin sockets, relay, VP8 ni sesión. No se ejecutó en un Windows 7 real.
Pendiente: libvpx necesita make y nasm/yasm, y el generador de nanopb necesita protobuf y grpcio-tools de PyPI. Ninguno está instalado. Próximo paso: autorizar esas herramientas, integrar libvpx y nanopb, y luego el transporte TCP con el relay de pruebas en Node.

## 019 · Claude · libvpx y nanopb integrados
El usuario autorizó instalar las herramientas.
- winget: NASM 3.02 y make 4.4.1 (ezwinports).
- PyPI, en un entorno de Python 3.13 propio en %LOCALAPPDATA%\KairosRemote\herramientas: protobuf 7.37.0 y grpcio-tools 1.86.0. Se eligieron versiones con más de dos semanas; las más nuevas tenían 8 y 12 días.
libvpx 1.17.0 (solo VP8, tiempo real, CRT estático, -D_WIN32_WINNT=0x0601) se compila con Herramientas/compilar-libvpx.sh. Problemas resueltos:
- Rutas con espacios: se compila en %LOCALAPPDATA%\KairosRemote\obra.
- El make nativo no entiende /c/...: se usan rutas C:/.
- Git Bash convertía /D en ruta: se usa -D.
- cmd.exe truncaba a 8191 caracteres la lista de fuentes del generador de proyectos, y faltaban vpx_dsp, vpx_mem, vpx_scale y el ensamblador: se obtiene el comando con make -n, se ejecuta con bash y se controla que estén las fuentes clave.
Archivos nuevos:
- Motor/src/video_vp8.cpp: kr_encoder_* y kr_decoder_*, con conversión BGRA/I420 BT.601 propia. Acota las dimensiones recibidas y ninguna excepción cruza la API en C.
- Motor/proto/kairos.proto y kairos.options: Hello, SessionRequest, SessionAccept, SessionReject, VideoFrame y Close, con tamaños fijos.
- Motor/src/messages.cpp: API kr_msg_* que valida identificadores no nulos, código de 9 cifras, bits de permiso, motivos y dimensiones. El video se maneja sin copias.
- nanopb entra por FetchContent con hash, y el código se genera al compilar.
Pruebas reales en x64 y x86: ctest con 4 de 4 suites (núcleo, TLS, video y mensajes).
- Video: error medio de aproximadamente 1 en 0-255; fotograma clave forzado; tamaño impar 161x121; 300 de 300 paquetes corruptos rechazados.
- Mensajes: mensajes hostiles armados a mano (nombre de 100 bytes, ID de 15 bytes, bit de permiso desconocido, sin ID, truncado) y 12 000 decodificaciones aleatorias sin fallos.
- Pantalla real de 1366x768 en esta PC: captura de 12,2 ms y codificación de 5,0 ms en x64 (17,4 y 8,9 ms en x86). Fotograma clave de unos 127 KB; los siguientes, de 4,7 a 5,2 KB.
- verificar-win7.ps1 correcto; las funciones de hilos de libvpx existen desde XP.
Límites: sin sockets, relay ni máquina de estados de sesión. Los tiempos son de un Windows 10 moderno, no de un Windows 7. No hay fuzzing con libFuzzer, solo entradas aleatorias. No se ejecutó en un Windows 7 real.
Próximo paso: hito 1. Transporte TCP en el núcleo, relay y señalización de pruebas en Node con TLS 1.3 y clave fijada, y una herramienta de consola que envíe la pantalla de un equipo y la muestre en otro tras SESSION_ACCEPT.

## 020 · Claude · Guía común, Windows Vista, panel web y entorno reproducible
Pedido del usuario:
- Dejar archivos y guías para que Claude y ChatGPT trabajen en conjunto sin errores y retomen donde quedó la otra.
- Que la aplicación se conecte a un panel web en kairosremote.grupokairosarg.com con las funciones del panel de referencia (envió 12 capturas) y que el equipo aparezca solo con su ID al instalar.
- Soportar 32 y 64 bits, Windows Vista, 7, 10 y 11, y Android 7 o superior, con pantalla adaptable.
- Instalar todas las herramientas y documentarlas para que ChatGPT instale las mismas.
Decisiones del propietario (preguntadas en esta intervención):
- Interfaz Windows **Win32 nativa en C++** (GDI+), en lugar de WPF.
- Panel **Django + PostgreSQL**.
Hallazgos verificados:
- La STL de MSVC 14.44 dice textualmente que su mínimo es Windows 7.
- .NET 4.8 no existe para Vista.
- Mbed TLS usa `BCRYPT_USE_SYSTEM_PREFERRED_RNG`, que Vista no tiene.
- Resolución: toolset v141_xp (incluido en Build Tools 2022) y entropía propia.
Archivos nuevos:
- AGENTS.md: única fuente de reglas; CLAUDE.md la importa.
- REQUISITOS.md, HERRAMIENTAS.md.
- En Herramientas/: preparar-entorno.ps1 (idempotente), verificar-entorno.ps1, probar-todo.ps1, verificar-windows.ps1 (reemplaza a verificar-win7.ps1, con modos vista y win7), requirements-generador.txt y android-paquetes.txt.
- Motor/src/entropia_windows.c.
Archivos modificados:
- Motor/CMakeLists.txt: KAIROS_WINDOWS_MINIMO, presets vista-*, WIN32_LEAN_AND_MEAN, /permissive- solo con v143, libvpx por toolset, entropía con MBEDTLS_PSA_DRIVER_GET_ENTROPY.
- compilar-libvpx.sh: segundo parámetro de toolset.
- test_main.cpp: la captura se omite e informa cuando el escritorio está bloqueado.
- DECISION-TECNOLOGIA.md (sección 020) y este Estado actual.
Herramientas instaladas en esta intervención:
- Componentes v141 y v141_xp (MSVC 14.16 y SDK 7.1A).
- Microsoft OpenJDK 17.0.21.
- Android cmdline-tools 24.0 en D:\Android\Sdk y platform-tools 37.0.3.
- Android, con el Android CLI y `--no-metrics`: plataforma 36, build-tools 36.0.0, NDK r29 (29.0.14206865) y CMake 3.31.6. `verificar-entorno.ps1`: «Entorno completo», 13 de 13.
Problemas resueltos (anotados en HERRAMIENTAS.md):
- Instalador de VS con código 8006 por nodos de MSBuild residuales.
- v141_xp está en `MSBuild\Microsoft\VC\v150`, no en v170.
- SDK 7.1A incompatible con /permissive-.
- C4505 de los encabezados de libvpx con VS 2017.
- PowerShell 5.1 parte `-v:minimal`.
- Caché de CMake con la ruta vieja de libvpx.
- sdkmanager 24.0 redirige al «Android CLI», que envía métricas salvo `--no-metrics`, y `;` en nombres de paquetes pasados a un .bat.
Pruebas ejecutadas: `Herramientas\probar-todo.ps1` con rc=0, TODO OK en 18 verificaciones:
- Registro SQLite y registro central.
- vista-x64, vista-x86, win7-x64 y win7-x86: configurar, compilar, ctest 4 de 4 y compatibilidad.
- La captura GDI quedó OMITIDA: la PC estaba bloqueada (LogonUI.exe activo), así que ningún proceso puede capturar la pantalla. Con la PC desbloqueada pasó en las entradas 017 a 019.
- Se confirmó que kairos_core.dll importa BCryptOpenAlgorithmProvider (entropía apta para Vista).
Límites:
- No se ejecutó en Vista ni en 7 reales.
- La entropía propia está probada en Windows 10 vía TLS, no en Vista.
- Asistir equipos con la sesión bloqueada o con UAC requerirá que el servicio de Windows capture el escritorio seguro (Winlogon).
Próximo paso: el indicado en Estado actual (panel Django y alta automática).

## 021 · Claude · Panel web Django y alta automática de dispositivos
Pedido del usuario: continuar con el panel web y el alta automática (aprobado: «Sí, seguí»).
Decisiones del propietario: ninguna nueva (Django + PostgreSQL ya aprobado en 020).
Cambios y archivos:
- `Panel/` nuevo: kairos_panel/ (settings con modos desarrollo y producción, urls, wsgi), dispositivos/ (models, servicios, api, vistas, forms, admin, migraciones 0001 y 0002 con trigger, plantillas y 4 archivos de prueba), templates/, static/panel/ (CSS del diseño 4 e icono de la marca), pg_local.py (PostgreSQL de desarrollo), simular_dispositivo.py, requirements.txt (Django 5.2.20, psycopg 3.3.10) y README.md con el contrato de la API.
- Herramientas: preparar-entorno instala los binarios de PostgreSQL 17 y el entorno del panel; verificar-entorno los muestra; probar-todo agrega check, migraciones al día y pruebas del panel.
Pruebas ejecutadas:
- `manage.py test dispositivos`: 35 de 35 OK, contra PostgreSQL 17.
  - API: validación, límites, clave de alta, bajas, ID que no sirve como credencial.
  - Base de datos: trigger de inmutabilidad, unicidad y 9 cifras.
  - Concurrencia real con hilos: 12 altas simultáneas del mismo token dan 1 ID; 40 instalaciones dan 40 IDs; 8 instalaciones con 8 códigos posibles, todas resueltas.
  - Panel: ingreso, 403 sin permiso, contadores, búsqueda con acentos y por ID parcial o con espacios, filtros, edición por rol, baja y reactivación.
- De punta a punta con runserver: dos equipos simulados se dieron de alta (IDs 140 256 574 y 362 393 762) y aparecieron solos en Equipos como «Sin asignar» y «En línea». Pasado un minuto pasaron a «Sin conexión».
- Navegador integrado a 390, 1024 y 1920 px: sin desplazamiento horizontal. La tabla se desplaza dentro de su recuadro.
Problemas encontrados y resueltos:
- `pg_ctl start` colgaba a subprocess porque el servidor heredaba las tuberías.
- El paquete embebido no trae psql: la base se crea con psycopg.
- Con la configuración regional `C`, la búsqueda no encontraba «Óptica» buscando «óptica». Se recreó el clúster con el proveedor builtin C.UTF-8; en producción la base debe ser UTF-8 con mayúsculas Unicode.
- Filtros desbordados en anchos medianos y página ensanchada en móvil por `1fr` en la grilla.
Cuenta local de prueba: `admin-prueba`, con la contraseña en %LOCALAPPDATA%\KairosRemote\panel\admin-prueba.txt (solo esta PC, fuera del repositorio).
Límites:
- El panel no está desplegado.
- La API todavía no la usa ninguna app real, solo el simulador.
- Sin auditoría de accesos ni historial de sesiones.
Próximo paso: el indicado en Estado actual.

## 022 · Claude · La app de Windows se registra sola en el panel
Pedido del usuario: seguir con el próximo paso: que la app de Windows se registre sola (aprobado: «Sí, seguí»).
Decisiones del propietario: ninguna nueva. Decisión técnica propia, registrada en DECISION-TECNOLOGIA.md: no se usa WinHTTP, porque en Vista no negocia TLS 1.2 ni 1.3. En su lugar, Winsock más el TLS 1.3 del motor, con raíces ISRG X1 y X2 incluidas.
Cambios y archivos:
- Motor:
  - `kairos.h`: `kr_random_bytes`, `kr_tls_client_new_ca`, `kr_panel_build_request`, `kr_panel_parse_response` y los errores `KR_ERR_CERT` y `KR_ERR_FORMAT`.
  - `src/tls.cpp`: modo de autoridades con doble comprobación.
  - `src/panel.cpp`: nuevo, HTTP/1.0 + JSON con validación estricta.
  - Pruebas: `tests/test_panel.cpp` (nuevo), casos con autoridades en `test_tls.cpp` y `tests/ca_prueba.h` con autoridades de prueba.
  - `test_main.cpp`: la captura se omite en una sesión RDP minimizada.
- `Windows/` nuevo:
  - Código en `src/`: `principal.cpp` (ventana), `trabajador.cpp` (alta y señal), `conexion.cpp` (URL, socket y TLS), `identidad.cpp` (DPAPI), `inventario.cpp` y `raices_panel.h`.
  - `KairosRemote.manifest` (Vista a 11, asInvoker, DPI).
  - `tests/test_app.cpp`, `CMakeLists.txt` y `README.md`.
  - `Motor/CMakeLists.txt` lo compila con los mismos presets (opción `KAIROS_BUILD_APP`).
- Documentación: DECISION-TECNOLOGIA (022), DEPENDENCIAS (raíces y material de prueba), PROTOCOLO (HTTP del panel), Motor/README, Panel/README, HERRAMIENTAS (3 problemas nuevos), VPS-Y-COMPATIBILIDAD (requisitos del servidor y matriz), PLAN y AGENTS.
Pruebas ejecutadas y resultado real:
- `probar-todo.ps1` (resumen copiado de la salida):
    OK     Registro SQLite (python -B Registro/test_registry.py)
    OK     Registro central (npm test)
    OK     Panel: PostgreSQL de desarrollo
    OK     Panel: manage.py check
    OK     Panel: migraciones al dia
    OK     Panel: pruebas (manage.py test)
    OK     Motor vista-x64 configurar
    OK     Motor vista-x64 compilar
    OK     Motor vista-x64 pruebas
    OK     Motor vista-x64 compatible con vista
    OK     Motor vista-x86 configurar
    OK     Motor vista-x86 compilar
    OK     Motor vista-x86 pruebas
    OK     Motor vista-x86 compatible con vista
    OK     Motor win7-x64 configurar
    OK     Motor win7-x64 compilar
    OK     Motor win7-x64 pruebas
    OK     Motor win7-x64 compatible con win7
    OK     Motor win7-x86 configurar
    OK     Motor win7-x86 compilar
    OK     Motor win7-x86 pruebas
    OK     Motor win7-x86 compatible con win7
    TODO OK
- Antes de empezar, la misma batería dio TODO OK en 22 verificaciones.
- ctest en cada preset: 6 suites (núcleo, tls, video, mensajes, panel y app), todas correctas.
- `verificar-windows`: KairosRemote.exe vista-x86 importa solo funciones de Vista (subsistema 6.00). El manifiesto queda embebido, incluido `dpiAwareness`.
- De punta a punta en esta PC (Windows 10 21H2 x64), con el panel de desarrollo:
  - Primer arranque: alta nueva, ID 778 177 712. En el panel figuran el nombre del equipo, «Windows 10 (10.0.19044)», x64 y 0.1.0, en línea.
  - Segundo arranque con la misma identidad: mismo ID (respuesta 200), sin crear otro equipo.
  - Señal renovada cada ~31 s (última señal 22:46:13 → 22:46:44).
  - Panel apagado: «Sin conexión» con el ID visible, reintentos a los 5, 10 y 20 s. Al levantarlo, volvió sola a «En línea».
  - TLS 1.3 mediante un proxy Python con una autoridad de prueba para localhost:
    - Con la autoridad equivocada, la app cortó la conexión (alerta unknown_ca), mostró «Conexión no segura» y no envió el token.
    - Con la correcta, TLS 1.3 con TLS_AES_256_GCM_SHA384 y alta correcta (ID 340 654 349).
  - Binario de producto vista-x86 (32 bits en WOW64) por TLS: ID 763 065 417, arquitectura informada x64, que es la real.
- Ventana capturada con PrintWindow a 1366×715 (maximizada), 1000×650, 784×561 y 364×601, sin texto superpuesto. Se corrigieron un solapamiento en ancho chico y el espacio variable entre «KAIROS» y «REMOTE».
Límites, riesgos o pendientes:
- Sin probar en Vista ni en 7 reales (hacen falta máquinas virtuales).
- Ctrl+C y el control de instancia única no se probaron en forma automática.
- La identidad es por usuario de Windows hasta que existan el servicio y el instalador.
- El panel de producción debe ofrecer TLS 1.3 con Let's Encrypt.
- Los equipos de prueba creados quedan en la base de desarrollo local, no en producción.
- En esta sesión de escritorio remoto minimizada la prueba de captura GDI queda «OMITIDA»; no es una falla del código.
Próximo paso: el indicado en Estado actual.

## 023 · ChatGPT · Prueba integrada del cliente Windows y revisión visual
Pedido del usuario: retomar la entrega de Claude, revisar funcionamiento y diseño y dejar una versión para probar.
Decisiones del propietario: ninguna nueva.
Cambios y archivos: Probar Kairos Windows.cmd, Panel/prueba_windows.py y verificar_prueba.py, Windows/src/principal.cpp, marca.rc y CMakeLists.txt. Marca embebida, botón de copia y F2 para el menú web solo en la prueba local. Guías de Windows, diseño y plan actualizadas.
Pruebas: entorno completo. Batería antes y después, 22 OK cada vez, 35 pruebas Django, 6 suites por preset. Resumen final:
```
OK     Registro SQLite (python -B Registro/test_registry.py)
OK     Registro central (npm test)
OK     Panel: PostgreSQL de desarrollo
OK     Panel: manage.py check
OK     Panel: migraciones al dia
OK     Panel: pruebas (manage.py test)
OK     Motor vista-x64 configurar
OK     Motor vista-x64 compilar
OK     Motor vista-x64 pruebas
OK     Motor vista-x64 compatible con vista
OK     Motor vista-x86 configurar
OK     Motor vista-x86 compilar
OK     Motor vista-x86 pruebas
OK     Motor vista-x86 compatible con vista
OK     Motor win7-x64 configurar
OK     Motor win7-x64 compilar
OK     Motor win7-x64 pruebas
OK     Motor win7-x64 compatible con win7
OK     Motor win7-x86 configurar
OK     Motor win7-x86 compilar
OK     Motor win7-x86 pruebas
OK     Motor win7-x86 compatible con win7
TODO OK
```
Primera alta 201, reapertura 200, una fila en PostgreSQL y heartbeat 200 cada 30 s. Capturas Win32 de 1366×715, 984×581 y 364×581 sin solapamientos. Con la prueba abierta, python -B Panel/verificar_prueba.py dio 3 OK. Edge aislado comprobó la demo por URL con ID del registro, sus diez categorías, solicitud simulada, recientes y favoritos. Diseño web probado en siete tamaños de escritorio y ancho 320 con desplazamiento vertical.
Límites: el menú sigue siendo demo web. No verificados directamente F2 ni la escritura al portapapeles. Se observó demora por permisos de renombrado de pg_wal durante limpieza de la base temporal, terminó correctamente. Revisar si persiste sin manipular archivos internos. Vista y 7 reales y sesiones pendientes. VPS intacta. Cerrar la ventana antes de recompilar.
Próximo paso: evaluar la prueba con el usuario y trasladar navegación y tarjetas a Win32.

## 024 · ChatGPT · Ajustes nativos e inventario administrativo
Pedido del usuario: separar aplicación y panel, administrar equipos y clientes, descargar y consultar el acceso local.

Decisiones del propietario: conservar la configuración en el dispositivo y registrar automáticamente su ficha técnica.

Cambios y archivos: Windows/src/preferences.inc, inventario y lanzadores separados. Motor incorpora datos opcionales. Panel/dispositivos añade migración 0003, vistas, permisos y pruebas. Panel/empaquetar_prueba.py genera los ZIP. Ver ambos README. Mantener las credenciales fuera de Git.

Pruebas ejecutadas y resultado real: alta, señal, CPU y RAM reales, persistencia del acento tras reinicio en perfil temporal, ingreso y seis vistas en Edge a 1366 y 390 px sin desborde horizontal. Dos ZIP comprobados. Herramientas/probar-todo.ps1

```
OK     Registro SQLite (python -B Registro/test_registry.py)
OK     Registro central (npm test)
OK     Panel: PostgreSQL de desarrollo
OK     Panel: manage.py check
OK     Panel: migraciones al dia
OK     Panel: pruebas (manage.py test)
OK     Motor vista-x64 configurar
OK     Motor vista-x64 compilar
OK     Motor vista-x64 pruebas
OK     Motor vista-x64 compatible con vista
OK     Motor vista-x86 configurar
OK     Motor vista-x86 compilar
OK     Motor vista-x86 pruebas
OK     Motor vista-x86 compatible con vista
OK     Motor win7-x64 configurar
OK     Motor win7-x64 compilar
OK     Motor win7-x64 pruebas
OK     Motor win7-x64 compatible con win7
OK     Motor win7-x86 configurar
OK     Motor win7-x86 compilar
OK     Motor win7-x86 pruebas
OK     Motor win7-x86 compatible con win7
TODO OK
```

Límites, riesgos o pendientes: puede aparecer un segundo registro del perfil temporal. No borrar reservas. Los ZIP requieren servidor en la misma PC. Las preferencias de funciones futuras solo persisten. Sin cambios en VPS.

Próximo paso: completar las dos tarjetas de la propuesta 4 en Win32 sin perder Ajustes ni el registro. Actualizar esta guía al terminar cada intervención.

## 025 · ChatGPT · Inicio Win32 y borradores de versiones
Pedido del usuario: propuesta 4 con ajustes, acceso al panel, requisitos VPS y actualización automática.

Decisiones del propietario: carga administrativa y actualización automática en equipos gestionados con Internet, también en segundo plano. Ver REQUISITOS.md.

Cambios y archivos: Windows/src/home.inc y destination.h, principal.cpp, Motor/tests/test_panel.cpp. Panel/dispositivos incorpora ReleaseDraft, migración 0004 aplicada localmente, permisos, formulario y pruebas. Se regeneraron los dos ZIP. Servidor y app independientes. Consultar ambos README.

Pruebas ejecutadas y resultado real: antes de editar falló LNK1104 por la DLL vista-x86 abierta. Se cerró la instancia y se volvió a abrir tras compilar. Inicio 1366×715 y 389×651, F2 y rechazo del ID propio observados. Alta y señal HTTP 200. Edge autenticado, Versiones a 390 y 1366 px, descargas x86 y x64 con SHA-256 coincidente. 40 pruebas Django. Resumen final

```
OK     Registro SQLite (python -B Registro/test_registry.py)
OK     Registro central (npm test)
OK     Panel: PostgreSQL de desarrollo
OK     Panel: manage.py check
OK     Panel: migraciones al dia
OK     Panel: pruebas (manage.py test)
OK     Motor vista-x64 configurar
OK     Motor vista-x64 compilar
OK     Motor vista-x64 pruebas
OK     Motor vista-x64 compatible con vista
OK     Motor vista-x86 configurar
OK     Motor vista-x86 compilar
OK     Motor vista-x86 pruebas
OK     Motor vista-x86 compatible con vista
OK     Motor win7-x64 configurar
OK     Motor win7-x64 compilar
OK     Motor win7-x64 pruebas
OK     Motor win7-x64 compatible con win7
OK     Motor win7-x86 configurar
OK     Motor win7-x86 compilar
OK     Motor win7-x86 pruebas
OK     Motor win7-x86 compatible con win7
TODO OK
```

Límites, riesgos o pendientes: ZIP solo para localhost. Un borrador no acredita autenticidad. No hay actualización, servicio, instalación, sesiones, historial ni favoritos operativos. Sin acceso a producción. La cuenta local usa el archivo privado del entorno.

Próximo paso: seguir el piloto de Panel/README.md. Preparar firma fuera de la VPS, instalador y pruebas de recuperación antes de distribuir. Mantener la bitácora al terminar.

## 026 · ChatGPT · Interfaces compactas, APK y piloto Ubuntu
Pedido del usuario: revisar panel y Windows, simplificar ajustes, generar APK y comandos VPS.

Decisiones del propietario: mantener identidad propia y adaptar la interfaz a distintos tamaños.

Cambios y archivos: Android/ con Kotlin y herramientas SDK, Panel/ con tema administrativo y soporte de borradores y descargas APK, Windows/src con escala y explicación de ajustes. VPS-PILOTO.md contiene los comandos. APK local en %LOCALAPPDATA%/KairosRemote/panel/paquetes y borrador 0.1.0 en el panel local.

Pruebas ejecutadas y resultado real: inicial 22 OK. Edge 10 vistas a 1366 y 390 sin desborde de página. Descargas Windows x86 y x64 y APK con hash coincidente. Carga del APK como borrador local confirmada. Windows x64 a 1366×715 con F2, x86 a 389×651 y maximizado. apksigner v2 y v3 OK, aapt API 24 a 36 objetivo. Bash -n correcto. Final con 41 pruebas Django

```
OK     Registro SQLite (python -B Registro/test_registry.py)
OK     Registro central (npm test)
OK     Panel: PostgreSQL de desarrollo
OK     Panel: manage.py check
OK     Panel: migraciones al dia
OK     Panel: pruebas (manage.py test)
OK     Motor vista-x64 configurar
OK     Motor vista-x64 compilar
OK     Motor vista-x64 pruebas
OK     Motor vista-x64 compatible con vista
OK     Motor vista-x86 configurar
OK     Motor vista-x86 compilar
OK     Motor vista-x86 pruebas
OK     Motor vista-x86 compatible con vista
OK     Motor win7-x64 configurar
OK     Motor win7-x64 compilar
OK     Motor win7-x64 pruebas
OK     Motor win7-x64 compatible con win7
OK     Motor win7-x86 configurar
OK     Motor win7-x86 compilar
OK     Motor win7-x86 pruebas
OK     Motor win7-x86 compatible con win7
TODO OK
```

Límites, riesgos o pendientes: sin teléfono conectado ni emulador. No se ejecutó Android ni se desplegó el piloto. Sin sesiones reales, actualizador o firma de producción. El APK contacta el dominio del piloto en primer plano, sin usar localhost. No subir la clave de prueba. Mantener los borradores separados de la publicación.

Próximo paso: registrar pruebas de teléfono y piloto autorizado en esta guía y VPS-Y-COMPATIBILIDAD.md.

## 027 · Claude · Diseño «Nébula» en la app y panel completamente gráfico
Pedido del usuario: ver hasta dónde llegó ChatGPT; rediseñar la ventana principal (más moderna, futurista y profesional, con la esencia y los colores del logo) y el panel web, que debe ser todo gráfico sin mostrar Django, y que todo funcione.
Decisiones del propietario: el panel no muestra el administrador de Django; todo se gestiona desde pantallas propias.
Estado recibido: entrada 026 de ChatGPT más un cambio sin commit en `Windows/src/home.inc` (ondas decorativas y un ícono de monitor). Se incorporó: las ondas quedan suaves en el encabezado; el ícono se reemplazó por íconos vectoriales nuevos.
Cambios y archivos:
- Panel:
  - `dispositivos/cuentas.py` (nuevo): Usuarios, Roles y permisos, y Mi cuenta, con catálogo de permisos en español y reglas de seguridad (no desactivarse a sí mismo, no quitarse el acceso a Usuarios, superusuarios solo para superusuarios, permisos ajenos al catálogo conservados).
  - Migración 0005: Administrador recibe usuarios, roles, configuración y versiones, como ya preveía apps.ROLES.
  - Eliminación de clientes sin equipos; datos de gráficos en Equipos.
  - Sin `django.contrib.admin`: se quitaron `admin.py`, `templates/admin/` y `admin.css`, y `/admin/` devuelve 404.
  - Plantillas rediseñadas: base, ingreso, equipos, ficha, clientes, versiones, descargas (también pública), configuración, usuarios, roles, mi cuenta y 403.
  - Recursos nuevos: `iconos.html` (íconos SVG propios), `campo.html`, `kairos.css` reescrito y `panel.js` (menú móvil, avisos, copiar ID y lista en vivo).
  - Pruebas: `tests/test_cuentas.py` (13 pruebas nuevas); `test_management.py` comprueba el 404 de `/admin/`.
- App de Windows:
  - `src/home.inc` reescrito: íconos vectoriales, tarjetas de vidrio, anillo del logotipo, ID segmentado, mosaicos de estado y resaltado al pasar el mouse.
  - `principal.cpp`: paleta «Nébula», fondo con brillo y retícula, mensajes de mouse y cursor de mano.
  - `marca.rc`: incrusta `Icono.png` (unos 300 KB más).
- Documentación: Panel/README, Windows/README, Diseno/GUIA-INTERFAZ (sección 027) y PLAN.
Pruebas ejecutadas y resultado real:
- Antes de cambiar nada: `probar-todo.ps1` TODO OK en 22 verificaciones (41 pruebas Django).
- Después:
```
OK     Registro SQLite (python -B Registro/test_registry.py)
OK     Registro central (npm test)
OK     Panel: PostgreSQL de desarrollo
OK     Panel: manage.py check
OK     Panel: migraciones al dia
OK     Panel: pruebas (manage.py test)
OK     Motor vista-x64 configurar
OK     Motor vista-x64 compilar
OK     Motor vista-x64 pruebas
OK     Motor vista-x64 compatible con vista
OK     Motor vista-x86 configurar
OK     Motor vista-x86 compilar
OK     Motor vista-x86 pruebas
OK     Motor vista-x86 compatible con vista
OK     Motor win7-x64 configurar
OK     Motor win7-x64 compilar
OK     Motor win7-x64 pruebas
OK     Motor win7-x64 compatible con win7
OK     Motor win7-x86 configurar
OK     Motor win7-x86 compilar
OK     Motor win7-x86 pruebas
OK     Motor win7-x86 compatible con win7
TODO OK
```
- Panel en el navegador integrado:
  - A 1440×900: Equipos, ficha, Usuarios, alta de usuario con rol (formulario real, el usuario quedó con el rol Técnico), Roles, Clientes (alta real), Versiones, Configuración, Descargas e ingreso.
  - A 390×844: sin desplazamiento horizontal (`scrollWidth` 390); el menú lateral se abre y se cierra.
  - `/admin/` y `/admin/auth/user/` dan 404.
- App win7-x64 contra el panel local, capturada con PrintWindow:
  - Tamaños: 1366×715 (maximizada), 820×620 y 380×700.
  - Interacción: 5 cifras escritas (el bloque activo brilla); el propio ID con Enter muestra «Es el ID de este equipo».
  - Recientes y Ajustes (F2).
  - Se corrigió el degradado de brillo, que GDI+ repetía como franjas.
Límites, riesgos o pendientes:
- Ajustes de Windows toma la paleta nueva, pero todavía no las tarjetas de vidrio.
- Android no se rediseñó.
- No se probó en Vista ni en 7 reales.
- En la base de desarrollo quedaron el usuario «tecnico-prueba» (contraseña aleatoria no guardada) y el cliente «Farmacia Centro», creados al probar.
Próximo paso: el indicado en Estado actual.

## 028 · Claude · Carpetas ordenadas como kairos-tv
Pedido del usuario: ordenar el proyecto como `D:\PROYECTOS KAIROS SOFTWARE\KAIROS TV\kairos-tv` para entender cómo está organizado. Antes preguntó en qué lenguaje está programado y si usa variables de entorno, Python y Django.
Decisiones del propietario: la estructura de kairos-tv como modelo. No se copió su `.env.production` con datos: aquí ningún `.env` con valores va al repositorio, solo `.env.example`.
Cambios y archivos (con `git mv`, el historial de cada archivo se conserva):

| Antes | Ahora |
|---|---|
| `Panel/manage.py`, `Panel/requirements.txt` | `manage.py`, `requirements.txt` (raíz) |
| `Panel/kairos_panel/` | `proyecto/` (`DJANGO_SETTINGS_MODULE=proyecto.settings`) |
| `Panel/dispositivos/` | `dispositivos/`, `api/` (antes `api.py` y `api_urls.py`) y `usuarios/` (antes `cuentas.py`) |
| `Panel/templates/`, `Panel/static/` | `templates/`, `static/` |
| `Panel/README.md` | `docs/PANEL.md` |
| `Panel/*.py` (pg_local, prueba_windows, simular, empaquetar, verificar) | `scripts/` |
| `Motor/` | `motor/` |
| `Windows/` | `app_windows/` |
| `Android/` | `app_movil/` |
| `Herramientas/` | `scripts/` |
| `CONTINUIDAD`, `REQUISITOS`, `DECISION-TECNOLOGIA`, `HERRAMIENTAS`, `PLAN-INTEGRACION`, `VPS-Y-COMPATIBILIDAD` (.md) | `docs/` |
| `VPS-PILOTO.md` | `despliegue/README.md` |
| `Diseno/` (`Marca/`, `Ventanas/`), `Imagenes/`, `App/` | `diseno_kairos_remote/` (`marca/`, `ventanas/`, `referencias/`, `maqueta_web/`) |
| `Registro/` y sus `.cmd` | `archivo/registro_laboratorio/` |
| `Abrir Panel Kairos.cmd`, `Probar Kairos Windows.cmd` | `scripts/` |

- **Nuevos:**
  - `README.md` en la raíz con el mapa del proyecto, las tecnologías, los entornos, la puesta en marcha y cómo probar todo.
  - Un `README.md` en cada carpeta: `proyecto`, `dispositivos`, `api`, `usuarios`, `templates`, `static`, `scripts`, `docs`, `diseno_kairos_remote`, `archivo` y `app_movil`.
  - `.env.example` con todas las variables del panel explicadas.
  - `proyecto/entorno.py`: lee `.env` y `.env.<entorno>` sin bibliotecas externas y sin pisar variables del sistema, con 2 pruebas en `proyecto/tests.py`.
- **Ajustados:**
  - Rutas en `probar-todo`, `preparar-entorno`, `verificar-entorno` y `compilar-libvpx.sh`.
  - Compilación: `motor/CMakeLists.txt` (`../app_windows`), `app_windows/marca.rc`, `app_movil/compilar.ps1` y la inclusión de `destination.h` en `motor/tests/test_panel.cpp`.
  - Scripts del panel y atajos `.cmd`.
  - Guía de despliegue: copia solo los archivos de Django a `/opt/krpilot/panel`, con `proyecto.wsgi`. La carpeta de paquetes sigue en `/opt/krpilot/paquetes`.
  - Comentarios del código, AGENTS.md (tabla de documentos, comandos y estructura) y todas las guías vigentes.
  - El historial de esta bitácora no se reescribió: las entradas anteriores conservan las rutas viejas; esta tabla las traduce.
Pruebas ejecutadas y resultado real:
- Antes de mover nada: la batería del commit 7928abd ya daba TODO OK en 22 verificaciones (entrada 027) y no había cambios sin commit.
- Después:
```
OK     Registro SQLite de laboratorio (archivo)
OK     Registro central de laboratorio (archivo, npm test)
OK     Panel: PostgreSQL de desarrollo
OK     Panel: manage.py check
OK     Panel: migraciones al dia
OK     Panel: pruebas (manage.py test)
OK     Motor vista-x64 configurar
OK     Motor vista-x64 compilar
OK     Motor vista-x64 pruebas
OK     Motor vista-x64 compatible con vista
OK     Motor vista-x86 configurar
OK     Motor vista-x86 compilar
OK     Motor vista-x86 pruebas
OK     Motor vista-x86 compatible con vista
OK     Motor win7-x64 configurar
OK     Motor win7-x64 compilar
OK     Motor win7-x64 pruebas
OK     Motor win7-x64 compatible con win7
OK     Motor win7-x86 configurar
OK     Motor win7-x86 compilar
OK     Motor win7-x86 pruebas
OK     Motor win7-x86 compatible con win7
TODO OK
```
- Panel desde la raíz: `manage.py check` sin problemas, migraciones al día y 55 pruebas correctas (las 53 anteriores más 2 de `.env`).
- `scripts/prueba_windows.py`: el panel de prueba responde en 8771 (`/salud/` y `/ingresar/`) y `verificar_prueba.py` da 3 OK.
- `empaquetar_prueba.py` arma los ZIP x86 y x64; su `Iniciar.cmd` apunta a `bin`.
- «Probar Kairos Windows.cmd» abre `motor\build\vista-x86\Release\KairosRemote.exe`.
- Verificador de enlaces de todos los `.md`, distinguiendo mayúsculas: 0 enlaces rotos.
Límites, riesgos o pendientes:
- Las carpetas `build/` del motor siguen fuera de git y se reutilizaron; CMake se reconfiguró solo.
- La guía de despliegue cambió y no se ejecutó en la VPS.
- Quien tenga accesos directos a las rutas viejas (por ejemplo, `Panel\manage.py`) debe actualizarlos.
Próximo paso: el indicado en Estado actual.

## 029 · Claude · Panel preparado para producción
Pedido del usuario: poner el proyecto en producción por pasos (preparar, repositorio nuevo, VPS). Esta entrada cubre solo el paso 1, desde una PC nueva que recibió la carpeta copiada.
Decisiones del propietario: publicar el panel en tres pasos.
Cambios y archivos:
- `proyecto/settings.py`: un `KAIROS_ENTORNO` desconocido impide arrancar (antes, `production` arrancaba en desarrollo con DEBUG); en producción los errores 500 van a la salida del proceso (journalctl) y el puerto predeterminado de la base es 5432; se toleran espacios en las listas de hosts y proxies.
- `requirements.txt`: gunicorn 26.2.0, solo fuera de Windows.
- `scripts/crear_base_local.py` (nuevo): usuario y base de desarrollo en el PostgreSQL del sistema.
- `.gitignore` (`entorno/`, `venv/`), `.env.example`, `proyecto/tests.py` (2 pruebas nuevas), README.md, scripts/README.md, docs/HERRAMIENTAS.md y docs/PANEL.md (rutas viejas).
Pruebas ejecutadas y resultado real:
- Panel contra un PostgreSQL 17 temporal: antes 55 pruebas correctas; después 57 (proyecto 4, dispositivos 23, api 18, usuarios 12). Migraciones al día. Registro SQLite de laboratorio: 4 correctas (antes de los cambios).
- Ensayo en modo producción en Windows con el cliente de pruebas de Django: redirección a HTTPS, host ajeno 400, `/admin/` 404, alta 201 con la IP de X-Real-IP, 8 pantallas en 200, error 500 sin detalle al usuario y registrado en la salida. `check --deploy`: solo W005 y W021 (HSTS en subdominios y precarga), que no se activan para no afectar otros sitios del dominio.
- `runserver` en 127.0.0.1:8770: ingreso y estáticos en 200.
- `probar-todo.ps1` NO se ejecutó: esta PC no tiene Visual Studio Build Tools ni `panel-venv`. El motor y la app de Windows no se compilaron y no se modificaron.
Límites, riesgos o pendientes:
- Gunicorn, Nginx y systemd sin probar: solo se comprobó que las dependencias tienen paquetes para Linux con Python 3.12.
- Los `.exe`, `.dll` y el APK no están en git ni en esta PC. Sin el APK, Descargas aparece vacía en producción.
Próximo paso: crear el repositorio nuevo en GitHub y subir `main`.

## 030 · Claude · Carpeta conectada a GitHub y entorno del panel
Pedido del usuario: vaciar la carpeta para clonar `https://github.com/Kairos-Software/kairos-remote.git`, crear el entorno, instalar dependencias y conectar con la base PostgreSQL actual.
Decisiones del propietario: el repositorio de GitHub es la referencia del proyecto. No se vació la carpeta: el historial local (17 commits) ya estaba completo en GitHub, que además tenía la entrada 029 (`9f1d5f1`). Se agregó `origin`, se avanzó `main` sin fusiones (`--ff-only`) y se comprobó que los archivos versionados son idénticos a un clon nuevo. Así se conservaron `KAIROS SOPORTE/` (regla 1) y `motor/build/`.
Cambios y archivos:
- Git: remoto `origin` y `main` sigue a `origin/main`. Sin push.
- Fuera de git: `entorno/` (Python 3.13; Django 5.2.20, psycopg 3.3.10, las mismas versiones que `panel-venv`), `.env` (`KAIROS_ENTORNO=desarrollo`) y `.env.desarrollo` (nombre, usuario, host y puerto 55440; la clave se sigue leyendo de `pg.secret`).
- README.md: cómo usar `entorno/` con el PostgreSQL embebido en lugar del servicio.
- En esta PC no hay PostgreSQL instalado como servicio: la base actual es la de `scripts/pg_local.py`, con los datos de desarrollo (2 usuarios, 3 roles, 7 equipos y el cliente de prueba).
Pruebas ejecutadas y resultado real:
- Con `entorno/`: `manage.py check` sin problemas, sin migraciones pendientes y 57 pruebas correctas.
- `git push --dry-run origin main`: «Everything up-to-date» (no confirma permiso de escritura).
- `probar-todo.ps1` sobre `9f1d5f1` (la entrada 029 no lo había podido correr):
```
OK     Registro SQLite de laboratorio (archivo)
OK     Registro central de laboratorio (archivo, npm test)
OK     Panel: PostgreSQL de desarrollo
OK     Panel: manage.py check
OK     Panel: migraciones al dia
OK     Panel: pruebas (manage.py test)
OK     Motor vista-x64 configurar
OK     Motor vista-x64 compilar
OK     Motor vista-x64 pruebas
OK     Motor vista-x64 compatible con vista
OK     Motor vista-x86 configurar
OK     Motor vista-x86 compilar
OK     Motor vista-x86 pruebas
OK     Motor vista-x86 compatible con vista
OK     Motor win7-x64 configurar
OK     Motor win7-x64 compilar
OK     Motor win7-x64 pruebas
OK     Motor win7-x64 compatible con win7
OK     Motor win7-x86 configurar
OK     Motor win7-x86 compilar
OK     Motor win7-x86 pruebas
OK     Motor win7-x86 compatible con win7
TODO OK
```
Límites, riesgos o pendientes:
- El permiso para hacer push desde esta PC se confirma recién en el primer push real (Git Credential Manager puede pedir iniciar sesión).
- La carpeta vacía `Panel/` quedó bloqueada por otro programa; git no la ve.
Próximo paso: el indicado en Estado actual.

## 031 · Claude · Relay en Python y primera sesión «solo ver»
Pedido del usuario: saber qué falta en la VPS para que haga de intermediario entre dos equipos, como TeamViewer, AnyDesk o RustDesk, y seguir con la app para conectarse a otro equipo por su ID, con cada dispositivo registrado una sola vez en la base.
Decisiones del propietario: el relay se escribe en Python, dentro del mismo repositorio. Lo aprobó al elegir entre Python y Node.js, que figuraba en DECISION-TECNOLOGIA.md.
Respuesta sobre la VPS: hace falta publicar el panel (paso 3), correr `manage.py relay` como servicio de systemd con el certificado de Let's Encrypt y abrir 7443/TCP en Hostinger y en `ufw`. No hay que instalar nada más. Los pasos están en despliegue/README.md y docs/VPS-Y-COMPATIBILIDAD.md, sin ejecutar. El ID único ya lo garantizaba la base (restricción única, trigger 0002 y alta idempotente).
Cambios y archivos:
- **Protocolo:**
  - Tramas WELCOME (7) y PING (8) y motivo de rechazo «no conectado» (5).
  - `kr_msg_encode/decode_welcome` en el motor, con pruebas.
  - `motor/PROTOCOLO.md` describe la sesión a través del relay.
- **Relay** (`relay/`, app de Django nueva, sin dependencias nuevas):
  - `protocolo.py`: tramas y Protocol Buffers mínimos con las validaciones del motor.
  - `servidor.py`: asyncio, TLS 1.3 y máquina de estados.
  - `basedatos.py`, modelo `Sesion` (migraciones 0001 y 0002, que da el permiso de ver sesiones a los roles) y `manage.py relay`.
  - Pantalla **Sesiones** con permiso propio en el catálogo de Roles.
  - `dispositivos/apps.py` crea los permisos de todas las apps antes de armar los roles.
- **App de Windows:**
  - `sesion.cpp/.h`: hilo de red no bloqueante con TLS del motor, cola de envío y captura y VP8 en otro hilo.
  - `tramas.h`: lector de tramas incremental.
  - `sesion_ui.inc`: aviso, barra «Compartiendo» y visor.
  - Integración en `home.inc` y `principal.cpp`, con la opción `--relay`.
  - `conexion.cpp/.h`: `parse_relay_url`, `relay_del_panel` y `conectar_socket`.
  - Pruebas nuevas en `tests/test_app.cpp`.
- **Panel:** desde 1200 px las tablas pasan a tarjetas. Antes, Equipos y Sesiones se desbordaban a lo ancho entre 960 y 1200 px. CSS `?v=29`.
- **Documentación:** relay/README.md, README.md, AGENTS.md, .env.example (`KAIROS_RELAY_*`), PROTOCOLO, DECISION-TECNOLOGIA, VPS-Y-COMPATIBILIDAD, despliegue (servicio `krpilot-relay`), PLAN-INTEGRACION, PANEL, HERRAMIENTAS y app_windows/README.md. `probar-todo.ps1` prueba también `relay`.
Pruebas ejecutadas y resultado real:
- Antes de cambiar nada: la batería sobre 9f1d5f1 daba TODO OK en 22 verificaciones (entrada 030), sin cambios pendientes.
- Después:
```
OK     Registro SQLite de laboratorio (archivo)
OK     Registro central de laboratorio (archivo, npm test)
OK     Panel: PostgreSQL de desarrollo
OK     Panel: manage.py check
OK     Panel: migraciones al dia
OK     Panel: pruebas (manage.py test)
OK     Motor vista-x64 configurar
OK     Motor vista-x64 compilar
OK     Motor vista-x64 pruebas
OK     Motor vista-x64 compatible con vista
OK     Motor vista-x86 configurar
OK     Motor vista-x86 compilar
OK     Motor vista-x86 pruebas
OK     Motor vista-x86 compatible con vista
OK     Motor win7-x64 configurar
OK     Motor win7-x64 compilar
OK     Motor win7-x64 pruebas
OK     Motor win7-x64 compatible con win7
OK     Motor win7-x86 configurar
OK     Motor win7-x86 compilar
OK     Motor win7-x86 pruebas
OK     Motor win7-x86 compatible con win7
TODO OK
```
- Django: 90 pruebas correctas.
  - 33 son del relay: protocolo con entradas hostiles y los mismos bytes que las pruebas del motor; servidor real en 127.0.0.1 con clientes por la red; pantalla, comando y base sin transacción.
  - Todas las pruebas de C++ pasan en los 4 presets.
- De punta a punta en esta PC, con el panel de desarrollo, `manage.py relay` y dos instancias de la app (carpetas `kr-tecnico` y `kr-caja`):
  - Win7-x64 sin cifrar: alta de los dos equipos (770 502 060 y 818 192 930) y conexión al relay.
  - Pedido por ID: el aviso mostró «770 502 060 · CLAUDIOA-PC», con el nombre verificado por el relay.
  - Al aceptar se abrió el visor con la pantalla real y la barra «Compartiendo».
  - Finalizar desde el receptor: «El otro equipo terminó la sesión.».
  - Rechazo: «El equipo rechazó la solicitud.».
  - ID 555 555 555: «El equipo no está conectado o el ID no existe.».
  - vista-x86 con relay TLS 1.3 (certificado de prueba para localhost, fuera del repositorio): solicitud, aceptación, imagen y Finalizar desde el técnico.
  - El historial quedó en la base y la pantalla Sesiones lo mostró (1024 px, sin desborde).
  - La interacción se hizo con un script que envía mensajes de teclado y mouse a las ventanas y las captura, porque la app no está instalada.
- Verificador de enlaces de los `.md`: 0 rotos.
Límites, riesgos o pendientes:
- Todo se probó en una sola PC: falta probar entre dos PC y por Internet. El relay de la VPS no se instaló ni se abrió el puerto.
- No se midió el tráfico real por sesión ni la carga con varias sesiones. La captura usa solo el monitor principal y la pantalla completa sin reducir, a 2,5 Mbps.
- El TLS termina en el relay: el servidor podría ver la imagen. Falta el cifrado de punta a punta.
- Si un técnico lento no da abasto, el relay descarta cuadros hasta el próximo cuadro clave (como máximo cada 3 s), y la imagen puede quedar congelada hasta entonces.
- Quedaron datos de desarrollo en la base local: los equipos de prueba 770 502 060, 818 192 930 y 696 678 706 (este último, de un lanzamiento con la carpeta mal escrita) y 3 sesiones.
Próximo paso: el indicado en Estado actual.

## 032 · Claude · Gestor de IDs con hardware y usuarios, y acceso a la VPS
Pedido del usuario:
- Decir qué hace falta para acceder a la VPS y verificar qué instalar o configurar, sin romper nada de lo que ya funciona allí.
- Agregar al panel, para Administradores, un gestor de los IDs de conexión: cuáles están registrados o en uso, y el equipo, sistema, procesador, memoria, discos (marca, capacidad, particiones, libre y usado) y usuarios de cada uno, en Windows y Android.
Decisiones del propietario: ninguna nueva. La VPS no se tocó.
Datos de la VPS (captura del panel de Hostinger): Ubuntu 24.04 LTS, KVM 1, IP 85.209.92.238, SSH como root, 38 reglas de firewall, copias diarias y 4 instantáneas. Verificado desde esta PC: el DNS de kairosremote.grupokairosarg.com resuelve a esa IP.
Cambios y archivos:
- **Motor:**
  - `kr_panel_build_hardware_request` con `kr_hardware`, `kr_disk` y `kr_partition`: JSON anidado, máximo de 16 discos, 32 particiones por disco y 32 usuarios. El libre no puede superar el total.
  - `KR_PANEL_MAX_REQUEST` pasa a 16 KiB. `kr_panel_build_inventory_request` sigue y usa la nueva.
  - Pruebas en `test_panel.cpp`.
- **App de Windows** (`inventario.cpp/.h`, `trabajador.cpp`):
  - Marca y modelo desde la BIOS, usuario actual (`GetUserName`) y cuentas locales habilitadas (`NetUserEnum`, enlaza `netapi32`).
  - Discos físicos con `IOCTL_STORAGE_QUERY_PROPERTY` (marca, modelo y conexión) y `IOCTL_DISK_GET_DRIVE_GEOMETRY_EX` (capacidad), abiertos sin acceso de lectura.
  - Unidades fijas con etiqueta, sistema de archivos y espacio, asignadas a su disco con `IOCTL_VOLUME_GET_VOLUME_DISK_EXTENTS`.
  - El inventario se relee cada 10 minutos. Si el detalle no entra o es inválido, se manda el inventario básico y la señal nunca se corta.
  - Pruebas en `test_app.cpp`.
- **Android** (`Main.kt`): marca y modelo, chip y núcleos, memoria total, almacenamiento interno y tarjetas SD. Los usuarios no se envían porque Android no los da a una app común.
- **Panel:**
  - Migración `dispositivos/0006_hardware_y_relay`: campos `fabricante`, `modelo`, `usuario_actual`, `usuarios`, `discos`, `relay_conectado` y `relay_ip`, más la configuración y la señal del relay en `ServerConfig`.
  - API: validación estricta de las listas (claves, tipos, tamaños y control de caracteres).
  - Relay: anota quién está conectado, manda su señal cada 30 s, aplica la configuración y rechaza con «bloqueado» si las sesiones nuevas están apagadas.
  - Pantalla **Gestor de IDs** (`/gestor-ids/`) con permiso propio `relay.gestionar_ids`, que solo tiene el rol Administrador (migraciones `relay/0003` y `0004`). Está en el menú «Plataforma».
  - Ficha del equipo: discos y particiones con barras para todos; los usuarios, solo para Administradores.
  - Filtro de tamaños `tamano`, que muestra «237,5 GB» como Windows.
- **Documentación:** PANEL (contrato y pantallas), relay, app_windows, app_movil y VPS-Y-COMPATIBILIDAD.
Pruebas ejecutadas y resultado real:
- Antes: TODO OK en la entrada 031, sobre 44e192f.
- Después:
```
OK     Registro SQLite de laboratorio (archivo)
OK     Registro central de laboratorio (archivo, npm test)
OK     Panel: PostgreSQL de desarrollo
OK     Panel: manage.py check
OK     Panel: migraciones al dia
OK     Panel: pruebas (manage.py test)
OK     Motor vista-x64 configurar
OK     Motor vista-x64 compilar
OK     Motor vista-x64 pruebas
OK     Motor vista-x64 compatible con vista
OK     Motor vista-x86 configurar
OK     Motor vista-x86 compilar
OK     Motor vista-x86 pruebas
OK     Motor vista-x86 compatible con vista
OK     Motor win7-x64 configurar
OK     Motor win7-x64 compilar
OK     Motor win7-x64 pruebas
OK     Motor win7-x64 compatible con win7
OK     Motor win7-x86 configurar
OK     Motor win7-x86 compilar
OK     Motor win7-x86 pruebas
OK     Motor win7-x86 compatible con win7
TODO OK
```
- Django: 100 pruebas correctas. Las nuevas cubren la API (hardware normalizado y 19 entradas inválidas), el relay (conexión registrada y borrada, sesiones apagadas) y el gestor (permisos, contadores, filtros, configuración inválida y válida, señal del relay, ficha y filtro de tamaños).
- APK de Android compilado y firmado con `app_movil/compilar.ps1`. No se probó en un teléfono.
- En esta PC, con panel, relay y una instancia vista-x86:
  - Llegaron «Gigabyte Technology Co., Ltd. Z270X-Ultra Gaming», 6 usuarios (ejecuta `grupokairos`) y los discos Kingston SA400S37960G (SATA, 894 GB) con C: y D:.
  - El gestor lo mostró «Conectado» y al cerrar la app quedó sin conexión. La ficha mostró discos y usuarios.
  - Desborde horizontal a 1440 px: ninguno.
- Hallazgo: el disco físico 0 de esta PC responde «el dispositivo no existe» (error 433) al pedirle el tamaño, y la unidad E: no se puede asignar a un disco. Lo confirmé con un script aparte. La app lo informa así y el panel lo muestra como «Windows no informa su capacidad» y «Unidades sin disco identificado».
Límites, riesgos o pendientes:
- Los usuarios de los equipos son datos personales: solo los ven los Administradores. Falta decidir si la app debe avisarlo en Ajustes.
- El inventario de Android no se probó en un teléfono.
- **VPS:** no hubo acceso. Para revisarla, propuse una clave SSH propia de esta PC que el propietario agrega en Hostinger («Clave SSH → Administrar»), nunca la contraseña de root en el chat, y una instantánea antes de cualquier cambio. El primer paso es solo lectura.
Próximo paso: el indicado en Estado actual.

## 033 · Claude · Relevamiento de la VPS (solo lectura)
Pedido del usuario: solo mirar la VPS, porque kairosremote ya está instalado. Controlar qué falta para que las apps se conecten entre sí usando la VPS como intermediaria, con el control y el registro en el panel para el usuario administrador. Pidió que lo hiciera todo yo.
Decisiones del propietario: autorizó generar la clave SSH y agregarla («Sí, generala», «hacelo todo vos»). La VPS no se modificó.
Cambios y archivos:
- **Clave SSH:** ed25519 `kairos-remote-claude@CLAUDIOA-PC`, en `C:\Users\grupokairos\.ssh\kairos_remote_vps`, fuera del repositorio y solo legible por el usuario de Windows.
  - La agregué desde hPanel (VPS → Configuración → Claves SSH) con el navegador integrado, después de que el propietario iniciara sesión.
  - La clave «kairos-software» que ya estaba es otra.
  - Al guardar, la «hostinger-managed-key» dejó de verse en la lista de hPanel; en el servidor tampoco estaba en `authorized_keys`. Las demás claves quedaron.
- **docs/VPS-Y-COMPATIBILIDAD.md:** relevamiento completo (sistema, servicios, puertos, firewall, instalación de Kairos Remote y qué falta).
Pruebas ejecutadas y resultado real:
- **Desde la PC, sin entrar:**
  - DNS a 85.209.92.238. `/salud/` responde 200 `{"estado": "ok"}`, `/ingresar/` 200, `/admin/` 404 y `/sesiones/` y `/gestor-ids/` 404, porque la versión publicada es anterior.
  - El TLS 1.3 de la app (motor y raíces incluidas) acepta el panel: lo probé con un programa aparte que hace solo el apretón TLS y un `GET /salud/`.
  - La cadena es leaf ← YE2 ← Root YE ← ISRG Root X2.
  - El puerto 7443 no es accesible desde afuera.
- **Por SSH, dos scripts de solo lectura:** `ss -lntup`, `systemctl`, `nginx -T`, `ufw`, `iptables -S`, `certbot certificates`, `psql -l`, `git log`, `pip freeze`, `showmigrations`, y de los `.env` solo los nombres de las variables.
- **En hPanel:** lectura de las 38 reglas del firewall «Nginx-RTMP».
- **probar-todo:** el primer intento falló en «Panel: PostgreSQL de desarrollo». El PostgreSQL local no se había cerrado bien y al recuperarse Windows le negó renombrar archivos WAL («Permission denied»), probablemente por el antivirus; el script no esperó. El segundo intento:
```
OK     Registro SQLite de laboratorio (archivo)
OK     Registro central de laboratorio (archivo, npm test)
OK     Panel: PostgreSQL de desarrollo
OK     Panel: manage.py check
OK     Panel: migraciones al dia
OK     Panel: pruebas (manage.py test)
OK     Motor vista-x64 configurar
OK     Motor vista-x64 compilar
OK     Motor vista-x64 pruebas
OK     Motor vista-x64 compatible con vista
OK     Motor vista-x86 configurar
OK     Motor vista-x86 compilar
OK     Motor vista-x86 pruebas
OK     Motor vista-x86 compatible con vista
OK     Motor win7-x64 configurar
OK     Motor win7-x64 compilar
OK     Motor win7-x64 pruebas
OK     Motor win7-x64 compatible con win7
OK     Motor win7-x86 configurar
OK     Motor win7-x86 compilar
OK     Motor win7-x86 pruebas
OK     Motor win7-x86 compatible con win7
TODO OK
```
- Django: 100 pruebas correctas.
Plan propuesto (no ejecutado; necesita pedido explícito del propietario):
1. En la PC: cambiar el puerto predeterminado del relay de 7443 a uno libre en la VPS (propuesto 8443, el «HTTPS alternativo», que las redes de empresas suelen dejar salir). Se cambia en `kPuertoRelay`, en `KAIROS_RELAY_PUERTO` y en la documentación. Después, push a GitHub.
2. En Hostinger: tomar una instantánea del VPS.
3. Actualizar el panel en `/proyectos-ks/kairos-remote/kairos-remote`:
   - `git pull --ff-only`;
   - `pip install -r requirements.txt` (sin bibliotecas nuevas);
   - `manage.py migrate` (`dispositivos 0006` y `relay 0001` a `0004`) y `collectstatic`, cargando `.env.produccion`;
   - reiniciar solo `gunicorn-kairosremote`.
4. Relay:
   - copia del certificado en `/etc/kairosremote-relay/`, con grupo `kairosremote`, renovada por un *deploy hook* de certbot;
   - `KAIROS_RELAY_ESCUCHAR`, `KAIROS_RELAY_PUERTO`, `KAIROS_RELAY_CERTIFICADO` y `KAIROS_RELAY_CLAVE` en `.env.produccion`;
   - servicio nuevo `kairosremote-relay` (usuario `kairosremote`, `manage.py relay`).
5. Firewall de Hostinger «Nginx-RTMP»: regla Accept TCP en el puerto elegido.
6. Comprobar:
   - TLS 1.3 al relay desde la PC;
   - el Gestor de IDs muestra «Relay en funcionamiento»;
   - una sesión entre dos PC.
No se toca Nginx, ningún otro sitio ni servicio, ni otras bases.
Límites, riesgos o pendientes:
- **Fuera de Kairos Remote** (informado, no tocado): certificados vencidos de `grupokairosarg.com` (2026-12-26), `acceso.` y `serverpanel.`. PostgreSQL y Webmin están abiertos a Internet (5432 y 10000).
- Let's Encrypt firma hoy con la jerarquía «Root YE» y la cruza con X2. Cuando deje de cruzarla, la app va a necesitar ISRG Root YE (y YR) entre sus raíces. Conviene agregarlas antes, desde letsencrypt.org y con hash verificado.
Próximo paso: el indicado en Estado actual.

## 034 · Claude · Panel actualizado y relay publicado en la VPS
Pedido del usuario: «Sí, hacelos». Aprobó los 7 pasos del plan de la entrada 033: cambiar el puerto, push, instantánea, actualizar el panel, instalar el relay, abrir el puerto y probar.
Decisiones del propietario: puerto del relay **8443** (propuesto en la 033 y aprobado con el plan). Push a GitHub y cambios en la VPS solo de Kairos Remote.
Cambios y archivos:
- **Código:**
  - Puerto predeterminado del relay de 7443 a 8443 (`kPuertoRelay`, `KAIROS_RELAY_PUERTO`, pruebas y documentación). Commit b3c01a1, subido a GitHub.
  - `manage.py relay` deja ver sus mensajes informativos en producción (`configurar_registro`); antes la configuración de Django los ocultaba. Tiene su prueba.
- **despliegue/README.md:** reescrito con la instalación real (rutas, servicios, firewall, hook del certificado, actualizar, comprobar y volver atrás). Antes describía un piloto `krpilot` que no existía.
- **VPS** (en orden, todo con SSH salvo la instantánea y el firewall, hechos en hPanel con el navegador integrado):
  1. Instantánea de Hostinger (2026-12-28 13:57, vence el 29).
  2. Respaldo propio en `/root/respaldos-kairosremote/`: volcado de la base `kairosremote` (14 tablas con datos), copias de los `.env` y commit anterior 9f1d5f1.
  3. `git merge --ff-only` a b3c01a1, sin bibliotecas nuevas, `migrate` (dispositivos 0006 y relay 0001 a 0004), `collectstatic`, `check --deploy` (solo W005 y W021, conocidos) y reinicio de `gunicorn-kairosremote` → `/salud/` ok.
  4. Relay:
     - `/etc/kairosremote-relay/` con la copia del certificado;
     - hook `/etc/letsencrypt/renewal-hooks/deploy/kairosremote-relay.sh`, que solo actúa con este dominio;
     - 4 variables `KAIROS_RELAY_*` al final de `.env.produccion`;
     - unidad `kairosremote-relay.service`, con copia en `/opt/paginas-services/`, habilitada y activa en 0.0.0.0:8443.
  5. Firewall «Nginx-RTMP»: regla Accept TCP 8443 desde cualquier origen (queda en la posición 38, antes del Drop) y «Aplicar cambios».
- No se tocó Nginx, ningún otro sitio ni servicio, ni otras bases. Después de los cambios siguen activos `nginx-paginas`, `meshcentral`, `gunicorn-kairosremote` y `kairosremote-relay`.
Pruebas ejecutadas y resultado real:
- **probar-todo:**
  - Con el cambio de puerto: el primer intento falló en «Registro central de laboratorio» (`pg_ctl stop` del PostgreSQL embebido de `archivo/`, el mismo bloqueo de archivos de Windows que en la 033). El segundo dio TODO OK en 22 verificaciones con 100 pruebas Django.
  - Al cerrar:
```
OK     Registro SQLite de laboratorio (archivo)
OK     Registro central de laboratorio (archivo, npm test)
OK     Panel: PostgreSQL de desarrollo
OK     Panel: manage.py check
OK     Panel: migraciones al dia
OK     Panel: pruebas (manage.py test)
OK     Motor vista-x64 configurar
OK     Motor vista-x64 compilar
OK     Motor vista-x64 pruebas
OK     Motor vista-x64 compatible con vista
OK     Motor vista-x86 configurar
OK     Motor vista-x86 compilar
OK     Motor vista-x86 pruebas
OK     Motor vista-x86 compatible con vista
OK     Motor win7-x64 configurar
OK     Motor win7-x64 compilar
OK     Motor win7-x64 pruebas
OK     Motor win7-x64 compatible con win7
OK     Motor win7-x86 configurar
OK     Motor win7-x86 compilar
OK     Motor win7-x86 pruebas
OK     Motor win7-x86 compatible con win7
TODO OK
```
  - Django: 101 pruebas correctas.
- **Desde la PC contra la VPS:**
  - `openssl s_client` al 8443: TLSv1.3 y verificación 0 (ok). Antes de «Aplicar cambios» el puerto seguía cerrado.
  - Programa aparte con el TLS de la app: apretón aceptado con las raíces de la app. Un HELLO con un token inventado: el relay cortó sin responder, como debe.
  - En la base: señal del relay cada 30 s (`relay_senal`) y configuración por defecto (acepta sesiones, 60 s).
- **Punta a punta en producción**, con dos instancias vista-x86 en esta PC, sin `--panel` (es decir, contra kairosremote.grupokairosarg.com):
  - Alta automática: **175 922 146** (técnico) y **691 895 557** (caja).
  - Pedido por ID: el aviso mostró «175 922 146 · CLAUDIOA-PC». Al aceptar, el visor mostró «Viendo la pantalla de 691 895 557 · Solo ver», con imagen en el 88 % de la zona de video.
  - Finalizar desde el técnico. En `relay_sesion` quedó `finalizada`, terminada por el técnico, permiso 1 y 37 s. En `dispositivos_equipo`, el inventario completo y la conexión al relay.
Límites, riesgos o pendientes:
- Los dos equipos de prueba (175 922 146 y 691 895 557, «CLAUDIOA-PC») quedaron registrados en producción. Se pueden dar de baja desde su ficha: el ID nunca se reutiliza.
- Probado solo en una PC y una red. Falta la prueba entre dos PC y por redes distintas.
- La app publicada en Descargas todavía no se actualizó: los equipos de los clientes necesitan esta versión para tener sesiones.
- Reiniciar el relay corta las sesiones en curso; las apps se reconectan solas.
- Siguen las observaciones ajenas de la 033 (certificados vencidos de otros dominios, y PostgreSQL y Webmin abiertos a Internet).
Próximo paso: el indicado en Estado actual.

## 035 · Claude · App de Windows publicada en Descargas
Pedido del usuario: «Publicar en Descargas».
Decisiones del propietario: publicar. Las descargas siguen privadas (solo para quien ingresa al panel) hasta que el propietario active «Permitir descargas públicas».
Cambios y archivos:
- `dispositivos/management_views.py`:
  - Antes, producción bloqueaba todos los paquetes de Windows porque los ZIP de laboratorio apuntan a la PC de desarrollo.
  - Ahora sirve solo `KairosRemote-windows-<arq>.zip` (de producción) y nunca `-prueba-`.
  - Muestra la versión si hay un `.version` válido.
- `descargas_cuerpo.html`:
  - «Portátil · Windows Vista SP2 a 11» y el chip «Versión».
  - Instrucciones nuevas: extraer y abrir `KairosRemote.exe`, aviso de SmartScreen por la falta de firma digital, y qué hace la sesión «solo ver».
  - Se quitó «La asistencia remota todavía no está habilitada».
- `scripts/empaquetar_produccion.py` (nuevo): ZIP con la carpeta `KairosRemote/` (`.exe`, `.dll` y `LEEME.txt`), más `.sha256` y `.version` desde vista-x86 y vista-x64. Los deja en `%LOCALAPPDATA%\KairosRemote\publicar`.
- `scripts/probar-todo.ps1`: `PGCTLTIMEOUT=300` (ver Pruebas).
- Prueba `ProduccionDescargasTests`. Documentación en despliegue/README.md (sección «Publicar la app en Descargas»), scripts/README.md, docs/PANEL.md y docs/HERRAMIENTAS.md (problema conocido del PostgreSQL local).
- **VPS:** código actualizado y reinicio solo de `gunicorn-kairosremote`. En `/proyectos-ks/kairos-remote/paquetes/` (640, grupo `kairosremote`) quedaron los dos ZIP y el APK, cada uno con su `.sha256` verificado con `sha256sum -c`.
Paquetes publicados:
| Paquete | Tamaño | SHA-256 |
|---|---|---|
| KairosRemote-windows-x86.zip (0.1.0) | 1206326 | `173f1cc115a8bb2362599a7b727449dce30195c2cd0a7fe638c6b2bcbfa194d6` |
| KairosRemote-windows-x64.zip (0.1.0) | 1297056 | `29740d795f1b36b02b9e8db0a42a933ae830d0957659fe2d069bed8bdc1ae1e2` |
| KairosRemote-prueba-android.apk | 1094166 | `7941f6c186fc01804a7ca5bb1983b7b250d7df8cefb5e3fffb311790b89778b2` |
Pruebas ejecutadas y resultado real:
- `verificar-windows.ps1 -Minimo vista` sobre los `.exe` y `.dll` de vista-x86 y vista-x64: «OK: compatibles con la carga en vista».
- El `.exe` de 32 bits es el mismo que se usó en la prueba de punta a punta contra la VPS en la entrada 034.
- probar-todo:
  - Dos intentos: FALLA en «Registro central de laboratorio». `pg_ctl` no detuvo el PostgreSQL embebido a tiempo: cada renombrado de WAL tardó unos 11 s por «Permission denied», unos 88 s en total frente a los 60 s de `pg_ctl`. El síntoma aparece en `postgres.log` desde el 2026-12-26 y empeora a medida que se acumulan WAL que no se pueden reciclar.
  - Antes, el PostgreSQL de desarrollo del panel había quedado en recuperación con el mismo síntoma; lo reinicié con `pg_local.py`.
  - Arreglo: `probar-todo.ps1` define `PGCTLTIMEOUT=300`, que `pg_local.py` y el laboratorio heredan. Con eso:
```
OK     Registro SQLite de laboratorio (archivo)
OK     Registro central de laboratorio (archivo, npm test)
OK     Panel: PostgreSQL de desarrollo
OK     Panel: manage.py check
OK     Panel: migraciones al dia
OK     Panel: pruebas (manage.py test)
OK     Motor vista-x64 configurar
OK     Motor vista-x64 compilar
OK     Motor vista-x64 pruebas
OK     Motor vista-x64 compatible con vista
OK     Motor vista-x86 configurar
OK     Motor vista-x86 compilar
OK     Motor vista-x86 pruebas
OK     Motor vista-x86 compatible con vista
OK     Motor win7-x64 configurar
OK     Motor win7-x64 compilar
OK     Motor win7-x64 pruebas
OK     Motor win7-x64 compatible con win7
OK     Motor win7-x86 configurar
OK     Motor win7-x86 compilar
OK     Motor win7-x86 pruebas
OK     Motor win7-x86 compatible con win7
TODO OK
```
  - Django: 102 pruebas correctas.
- Producción, desde afuera: `/descargas/` muestra los tres paquetes con versión y SHA-256 (con sesión iniciada), y `/salud/` está ok.
Límites, riesgos o pendientes:
- Sin firma Authenticode: Windows SmartScreen va a advertir al abrir el `.exe`. La firma requiere un certificado de firma de código (decisión y costo del propietario).
- El APK tiene firma de prueba y no se probó en un teléfono.
- Hay que actualizar los paquetes cada vez que cambie la app (`empaquetar_produccion.py` y los pasos de despliegue/README.md).
Próximo paso: el indicado en Estado actual.

## 036 · Claude · Descargas públicas activadas
Pedido del usuario: «Sí, activalas»; activar las descargas públicas de la app.
Decisiones del propietario: Descargas es pública. Cualquiera baja la app sin usuario del panel.
Cambios y archivos:
- **Producción:** `ServerConfig.downloads_enabled` pasó de False a True. Es la opción «Permitir descargas públicas» de Configuración.
  - Se cambió con el ORM desde `manage.py shell`, como el usuario `kairosremote`, por SSH.
  - Se puede apagar desde el panel en cualquier momento.
- **despliegue/README.md:** indica que las descargas públicas están activadas.
Pruebas ejecutadas y resultado real:
- Sin iniciar sesión, `https://kairosremote.grupokairosarg.com/descargas/` muestra «Descargar ZIP» (2) y «Descargar APK» (1). Ya no pide ingresar.
- Descarga anónima de `/descargas/x86/`, `/descargas/x64/` y `/descargas/android/`: HTTP 200, con el nombre de archivo correcto.
- Los SHA-256 coinciden con los publicados: `173f1cc1…`, `29740d79…` y `7941f6c1…`.
- probar-todo:
```
OK     Registro SQLite de laboratorio (archivo)
OK     Registro central de laboratorio (archivo, npm test)
OK     Panel: PostgreSQL de desarrollo
OK     Panel: manage.py check
OK     Panel: migraciones al dia
OK     Panel: pruebas (manage.py test)
OK     Motor vista-x64 configurar
OK     Motor vista-x64 compilar
OK     Motor vista-x64 pruebas
OK     Motor vista-x64 compatible con vista
OK     Motor vista-x86 configurar
OK     Motor vista-x86 compilar
OK     Motor vista-x86 pruebas
OK     Motor vista-x86 compatible con vista
OK     Motor win7-x64 configurar
OK     Motor win7-x64 compilar
OK     Motor win7-x64 pruebas
OK     Motor win7-x64 compatible con win7
OK     Motor win7-x86 configurar
OK     Motor win7-x86 compilar
OK     Motor win7-x86 pruebas
OK     Motor win7-x86 compatible con win7
TODO OK
```
- Django: 102 pruebas correctas.
Límites, riesgos o pendientes:
- Con la app pública, cualquiera que la instale aparece en Equipos con un ID y puede pedir sesiones. Conocer un ID no da acceso: el equipo asistido siempre acepta.
- `KAIROS_CLAVE_ALTA` está vacía en `.env.produccion` (verificado por longitud, sin leer el valor): el alta no exige clave.
  - Si se le pusiera un valor, la app publicada dejaría de poder registrarse, porque no envía `X-Kairos-Alta`.
  - Para limitar quién da de alta equipos, la clave tendría que viajar dentro del instalador.
- Siguen sin firma digital los `.exe`, por eso aparece el aviso de SmartScreen.
Próximo paso: el indicado en Estado actual.

## 037 · Claude (con ChatGPT/Codex) · Ver y controlar desde Android, control con mouse y teclado, portapapeles y acceso con contraseña
Pedido del usuario:
1. «Ver desde el celular».
2. Durante ese trabajo, pidió además:
   - controlar con mouse y teclado, más el portapapeles;
   - poder entrar con una contraseña sin la confirmación del usuario;
   - que todo sea fluido en Windows y en Android;
   - actualizar `main` y la VPS (con los comandos `git pull`, `pip install`, `migrate`, `collectstatic` y reinicio de gunicorn);
   - trabajar en conjunto con Codex de ChatGPT, instalado en esta PC, coordinado desde Claude.

Decisiones del propietario:
- **Control y portapapeles:** además de ver, el técnico controla con mouse y teclado y comparte el portapapeles.
- **Acceso sin confirmación con contraseña:** antes, PLAN-INTEGRACION pedía no habilitarlo por defecto.
  - **Queda así:** cada equipo lo activa en Ajustes con su propia contraseña, y viene desactivado.
  - **Controles:** se guarda la prueba derivada (nunca la contraseña), con bloqueo tras 5 fallos y la barra roja de sesión siempre visible.
- **Trabajo con dos IA:** ChatGPT/Codex trabaja junto con Claude, que coordina.

Cambios y archivos:
- **Protocolo** (motor/PROTOCOLO.md, motor/proto/kairos.proto y kairos.options, escrito por Claude antes de repartir):
  - INPUT (9): movimiento, botones, rueda, teclas VK y texto UTF-8; coordenadas 0..65535;
  - CLIPBOARD (10): texto de hasta 262144 bytes;
  - `SessionRequest.access_proof` y el motivo 6;
  - vectores de prueba.
- **Relay** (Claude): `relay/protocolo.py` (lectura y escritura con validación) y `relay/servidor.py`.
  - Reenvía INPUT solo del técnico con CONTROL, y CLIPBOARD en los dos sentidos con CLIPBOARD.
  - Pasa la prueba al receptor sin registrarla y deja pasar el motivo 6.
  - Límites: 400 INPUT por segundo y 256 KiB de portapapeles.
  - Pruebas: `relay/tests/test_control.py` (nuevo) y `test_cliente_android.py` (nuevo).
- **Android 0.2.0** (Claude, `app_movil/`):
  - `Protocolo.kt` y `Relay.kt`, sin dependencias de Android;
  - `Sesiones.kt`, con TLS 1.3 y el nombre del servidor verificado;
  - `Visor.kt`: MediaCodec VP8, gestos de control, teclado y portapapeles;
  - `Main.kt`: Conectar o Cancelar, contraseña y estado del servicio de sesiones;
  - el manifiesto con el visor;
  - `compilar.ps1`, que compila todos los `.kt`;
  - `pruebas/`: `PruebasProtocolo.kt`, `ClientePrueba.kt` y `probar.ps1`.
- **Motor 0.2.0** (Codex, revisado por Claude):
  - `kairos.h`, con la API de INPUT, CLIPBOARD y `access_proof`;
  - `messages.cpp`;
  - `access.cpp` (nuevo), con `kr_access_proof` sobre PBKDF2 de Mbed TLS PSA;
  - `utf8.h` (nuevo);
  - `capture_gdi.cpp`, que dibuja el cursor;
  - pruebas en `test_messages.cpp` y `test_control.cpp` (nuevo).
- **App de Windows 0.2.0** (Codex, revisado por Claude):
  - `sesion.cpp/.h`: permisos, acceso automático con comparación en tiempo constante y bloqueo, INPUT con prioridad sobre el video, 20 cuadros por segundo a 4000 kbps y TCP_NODELAY;
  - `control.h` (nuevo): SendInput y teclas pendientes;
  - `sesion_ui.inc`: Aceptar, Solo ver o Rechazar, barra «Controlando este equipo» y visor que envía mouse y teclado;
  - `clipboard.inc` (nuevo);
  - `access_ui.inc` (nuevo): contraseña en F2 → Seguridad;
  - campo «Contraseña» en el inicio;
  - `identidad.cpp`, con `acceso.bin` protegido con DPAPI y atado al ID;
  - el README, con los límites de UIPI y UAC.
- **scripts/probar-todo.ps1:** suma «Android: compilar APK» y «Android: protocolo y cliente del relay», y usa `manage.py test --noinput`.
- **Documentación:** relay/README.md, app_movil/README.md, app_windows/README.md (Codex) y docs/PLAN-INTEGRACION.md (filas 04, 05, 06 y 07).
- **Cómo se trabajó con Codex:**
  - **El encargo:** se lanzó en segundo plano con `codex exec -s workspace-write`, razonamiento alto y sin aprobaciones, con un encargo escrito que fija la especificación, el reparto de archivos y la prohibición de commits y de tocar producción.
  - **Su informe:** compiló los 4 presets. En su sandbox falló la suite `app` por DPAPI (error de Windows 2) y no pudo correr probar-todo, porque el sandbox no tiene acceso a `%LOCALAPPDATA%`.
  - **La revisión:** Claude revisó el diff (contraseña, control y portapapeles) y corrió todo afuera.

Pruebas ejecutadas y resultado real:
- Antes de modificar, probar-todo: TODO OK (22 verificaciones).
- Al terminar, probar-todo:
```
OK     Registro SQLite de laboratorio (archivo)
OK     Registro central de laboratorio (archivo, npm test)
OK     Panel: PostgreSQL de desarrollo
OK     Panel: manage.py check
OK     Panel: migraciones al dia
OK     Panel: pruebas (manage.py test)
OK     Android: compilar APK (app_movil\compilar.ps1)
OK     Android: protocolo y cliente del relay (app_movil\pruebas\probar.ps1)
OK     Motor vista-x64 configurar
OK     Motor vista-x64 compilar
OK     Motor vista-x64 pruebas
OK     Motor vista-x64 compatible con vista
OK     Motor vista-x86 configurar
OK     Motor vista-x86 compilar
OK     Motor vista-x86 pruebas
OK     Motor vista-x86 compatible con vista
OK     Motor win7-x64 configurar
OK     Motor win7-x64 compilar
OK     Motor win7-x64 pruebas
OK     Motor win7-x64 compatible con win7
OK     Motor win7-x86 configurar
OK     Motor win7-x86 compilar
OK     Motor win7-x86 pruebas
OK     Motor win7-x86 compatible con win7
TODO OK
```
- Django: 7 pruebas correctas. Kotlin: 19 pruebas del protocolo en la JVM, con bytes idénticos a relay/protocolo.py, más 7 pruebas del cliente Android contra el relay real:
  - ver la PC;
  - rechazo y equipo no conectado;
  - cierre desde la PC;
  - el celular rechaza que lo asistan;
  - token desconocido;
  - control con contraseña, con clic, tecla, texto y portapapeles de ida y vuelta;
  - contraseña incorrecta.
- Motor: los vectores PBKDF2 y los bytes del SESSION_REQUEST con prueba coinciden en C++, Python y Kotlin.

Despliegue (pedido explícito del propietario: «actualiza el repositorio en main y actualiza la VPS»):
- **Respaldo previo:** `/root/respaldos-kairosremote/`, sello 20261228-231325, con la base (15 tablas con datos), los `.env` y el commit anterior a31a138.
- **Actualización:** commit 850c827 con push a `main`. En la VPS: `git pull --ff-only`, `pip install -r requirements.txt`, `migrate` (sin migraciones nuevas), `collectstatic` y `check --deploy` (solo W005 y W021, que son intencionales).
  - Se reiniciaron `gunicorn-kairosremote` **y `kairosremote-relay`**. El comando que pasó el propietario reinicia solo gunicorn, pero el relay también debe reiniciarse, porque cambió el protocolo.
  - Quedaron los dos servicios `active`, `/salud/` responde ok y el relay escucha en 8443 con TLS 1.3. Un equipo se reconectó solo.
- **Descargas:** quedaron publicados en `/proyectos-ks/kairos-remote/paquetes/` (640, grupo `kairosremote`), cada uno con `sha256sum -c` OK:
  - `KairosRemote-windows-x86.zip` 0.2.0 (`eea03e7f…`);
  - `KairosRemote-windows-x64.zip` 0.2.0 (`a6970493…`);
  - `KairosRemote-prueba-android.apk` 0.2.0 (`71c76971…`).
- **Verificación desde afuera, sin iniciar sesión:**
  - `/descargas/` muestra «Versión 0.2.0» en los tres paquetes;
  - las tres descargas dan HTTP 200 con esos SHA-256;
  - `openssl s_client` al 8443 devuelve `TLSv1.3` y `Verify return code: 0`.

Límites, riesgos o pendientes:
- **Sin probar en equipos reales:**
  - nada de esto se probó todavía entre dos PC reales ni en un teléfono;
  - falta verificar a ojo el cursor, los clics, los arrastres, el teclado, el portapapeles y el acceso automático;
  - los 20 cuadros por segundo son lo configurado: falta medir.
- **Android:** sesiones solo desde Android 10 (TLS 1.3 de la plataforma). Android controlado: no existe, y MediaProjection pide permiso en cada sesión.
- **Windows:** sin ejecutarse como administrador no controla ventanas elevadas ni la pantalla de UAC (UIPI), y Ctrl+Alt+Supr no se puede enviar.
- **La prueba de la contraseña** puede repetirse por quien opere el relay mientras el TLS termine ahí. Está documentado en PROTOCOLO.md.
- **Compatibilidad:** la app 0.1.0 sigue funcionando con este relay, porque solo concede ver y nunca recibe INPUT ni CLIPBOARD.

Próximo paso: el indicado en Estado actual.

## 038 · Claude (con ChatGPT/Codex) · Ver y controlar un teléfono Android desde la PC, y Ajustes en Android
Pedido del usuario: «Del celular conectó a la PC, de la PC al celular no conectó. En el celular no tengo las opciones para configurar como en la PC (rendimiento, seguridad, entre otras) para poder controlar desde una PC un celular con Android. Corregí eso, trabajá con Codex, subí los cambios a main y actualizá producción.»

Decisiones del propietario:
- Android pasa a ser equipo asistido (ver y controlar desde otro equipo).
- Sigue el trabajo conjunto con Codex.
- Despliegue en la VPS con el procedimiento de despliegue/README.md.

Causa del fallo: la app Android 0.2.0 rechazaba toda solicitud entrante con «bloqueado» («El equipo no acepta solicitudes en este momento»), porque todavía no compartía su pantalla.

Cambios y archivos:
- **Protocolo:**
  - `SessionAccept.platform = 3` (`motor/proto/kairos.proto`);
  - motor/PROTOCOLO.md, sección «Android como equipo asistido», con las teclas y los gestos.
- **Relay:** `relay/protocolo.py` (`Plataforma`; `leer_aceptacion` devuelve también la plataforma) y `servidor.py` (la reenvía). Pruebas en `test_protocolo.py`, `test_servidor.py` y `test_control.py`.
- **Android 0.3.0 (Claude):**
  - `Relay.kt`: roles PREGUNTANDO y ASISTIDO, `aceptar`, `rechazar`, `enviarVideo` (con 2 fotogramas en cola como máximo; si no, pide un cuadro clave), INPUT y portapapeles como asistido.
  - `Protocolo.kt`: `leerInput`, `aceptacion` con plataforma, `video` y la prueba en la solicitud.
  - Nuevos:
    - `Gestos.kt` (traductor de INPUT, edición de texto y escala);
    - `Acceso.kt` (contraseña, comparación en tiempo constante y bloqueo de 10 minutos tras 5 fallos);
    - `Preferencias.kt` (ajustes, y la contraseña cifrada con AES-GCM del almacén de Android);
    - `Pantalla.kt` (MediaProjection y VP8 con MediaCodec, con repetición del último cuadro cada 500 ms, `max-fps-to-encoder` y reinicio al girar);
    - `Accesibilidad.kt` (dispatchGesture, acciones globales y edición del campo con foco);
    - `Compartir.kt` (solicitud y ventana de captura);
    - `ServicioRemoto.kt` (servicio en primer plano mediaProjection|specialUse, notificaciones con Finalizar y arranque con el teléfono).
  - Modificados:
    - `Sesiones.kt` (decisión de las solicitudes, contraseña y transmisión);
    - `Main.kt` (estado de Recibir asistencia y botón Ajustes);
    - `Visor.kt` (decodificador en baja demora; si se pierde un fotograma, espera el próximo cuadro clave);
    - `AndroidManifest.xml` (permisos, servicios, receptor, versión 3 / 0.3.0);
    - `res/` (configuración de accesibilidad);
    - `compilar.ps1` (copia `res/`).
- **Android, pantalla de Ajustes (Codex):** `Ajustes.kt`. Claude agregó la explicación de la «configuración restringida» de Android 13+.
- **Windows 0.3.0 y motor 0.3.0 (Codex):**
  - `kr_msg_session_accept.platform`;
  - visor con texto por WM_CHAR hacia Android (`teclado_android.h`), botones Atrás, Inicio y Recientes, y rectángulo de imagen recalculado al girar;
  - pruebas en `test_messages.cpp`, `test_video.cpp` (640x360 → 360x640 con el mismo decodificador), `test_control.cpp` y `test_app.cpp`.
- **Pruebas Android:**
  - `PruebasProtocolo.kt` suma 9 pruebas;
  - `ClientePrueba.kt` suma el modo `asistido` y escribe la salida siempre en UTF-8;
  - `relay/tests/test_cliente_android.py` suma «la PC ve y controla el celular», «solo ver no llega el control», «entrar al celular con contraseña» y «solicitudes apagadas».
- **Docs:** `app_movil/README.md` y este archivo.

Pruebas ejecutadas y resultado real:
- Antes de cambiar: el panel dio OK (120 pruebas). El paso de Android falló porque compilaba código a medio escribir. El motor no tenía cambios desde la entrada 037 (TODO OK).
- Codex, dentro de su sandbox: 4 presets OK; ctest 7 de 8, porque la prueba de DPAPI falla dentro del sandbox, igual que en la entrada 037.
- Al terminar, fuera del sandbox: probar-todo hasta Android, y el motor con sus 4 presets corrido aparte con los mismos comandos:

```
OK     Registro SQLite de laboratorio (archivo)
OK     Registro central de laboratorio (archivo, npm test)
OK     Panel: PostgreSQL de desarrollo
OK     Panel: manage.py check
OK     Panel: migraciones al dia
OK     Panel: pruebas (manage.py test)
OK     Android: compilar APK (app_movil\compilar.ps1)
OK     Android: protocolo y cliente del relay (28 pruebas Kotlin; 10 pruebas de punta a punta: Ran 10 tests ... OK)
       (probar-todo marcó FALLA en este paso solo porque, después del OK, el PostgreSQL local cortó la conexión
        al borrar la base de prueba: lo reinició la otra tarea que arrancaba en paralelo)
OK     Motor vista-x64 configurar, compilar, pruebas y compatible con vista
OK     Motor vista-x86 configurar, compilar, pruebas y compatible con vista
OK     Motor win7-x64 configurar, compilar, pruebas y compatible con win7
OK     Motor win7-x86 configurar, compilar, pruebas y compatible con win7
(motor: 8 de 8 pruebas en cada preset, DPAPI incluida)
```

Límites, riesgos o pendientes:
- Nada de lo de Android asistido se probó en un teléfono real todavía: captura, codificador VP8 del equipo, accesibilidad, notificaciones y giro.
- Android exige confirmar la captura en cada sesión, y con el teléfono bloqueado no se puede.
- En Android 13+ hay que permitir la «configuración restringida» para activar la accesibilidad.
- El portapapeles copiado a mano en el teléfono asistido no llega al técnico (Android no deja leerlo en segundo plano); lo copiado con Ctrl+C desde el técnico sí.
- En la PC de desarrollo, después de «Destroying test database», `DROP DATABASE` se queda varios minutos esperando un checkpoint del PostgreSQL embebido. Es el problema conocido de los WAL que Windows bloquea (docs/HERRAMIENTAS.md), no un error del código. Las pruebas que corté a mitad dejaron sesiones esperando y se terminaron con `pg_terminate_backend`, solo en la base local.

Próximo paso: entrada 039, con el pedido nuevo del propietario: portapapeles, fluidez, diseño, cuenta, panel (clientes, equipos, selección múltiple), Descargas, y un .exe portable con instalación e inicio con el sistema.

## 039 · Claude (con ChatGPT/Codex) · Portapapeles, fluidez, rediseño, cuenta, panel de clientes y equipos, .exe portable con instalación
Pedido del usuario (resumen fiel):
- el portapapeles no funciona en ningún sentido;
- la imagen no es tan fluida como en otros programas de acceso remoto;
- Ajustes y el acceso no presencial son feos y desproporcionados;
- falta iniciar sesión con una cuenta del panel para agregar el equipo a esa cuenta;
- en el panel: seleccionar varios equipos para eliminar, desactivar o modificar;
- clientes con apellido y nombre, número aleatorio, familia, dirección, provincia, país, celular/WhatsApp, correo y cantidad de equipos;
- equipos con tipo, marca, modelo, serie, número de parte, contraseña de usuario y de acceso remoto, ocultas con un ojo;
- Descargas elegante y con publicidad;
- un solo archivo portable que al cerrarse ofrezca instalarse, con inicio automático y que se pueda instalar a distancia sin perder el control;
- trabajar con Codex, subir a main y actualizar producción.

Decisiones del propietario:
- **Contraseñas de equipos:** las de usuario y de acceso remoto se guardan en el panel, cifradas (Fernet, `KAIROS_CLAVE_SECRETOS`) y visibles solo con el permiso `dispositivos.ver_contrasenas` (Administrador), con registro de quién las ve.
- **Instalación:** por usuario y sin administrador, así se puede hacer a distancia. La ventana de UAC no se ve desde el técnico.
- **Despliegue:** autorizado.

Cambios y archivos:
- **Panel (Codex):**
  - `dispositivos/` (modelos, migraciones `0007` y `0008`, la `0008` irreversible; `secretos.py`, vistas, formularios, plantillas `equipos`, `clients`, `ficha`, `seleccion`, `conexion`, `descargas_cuerpo`);
  - `api/` (`vincular`, `desvincular` y `cuenta` en enroll y heartbeat, con límite de 10 intentos cada 10 min);
  - `templates/`, `static/panel/`, `usuarios/views.py`, `proyecto/settings.py`, `.env.example`, `docs/PANEL.md`, `docs/HERRAMIENTAS.md`;
  - pruebas `test_gestion`, `test_migracion_clientes` y `test_vinculo`.
- **Dependencia nueva:** `cryptography==50.0.2` (publicada el 2026-09-30), con `cffi==2.1.1` y `pycparser==3.12` fijadas por Claude. Fechas verificadas en la API JSON de PyPI.
- **Windows y motor 0.4.0 (Codex):**
  - portapapeles con reintentos si otro programa lo tiene abierto y respaldo sin listener; el Ctrl+V que llega junto con el texto espera a que se termine de escribir;
  - VP8 en tiempo real, sin enviar cuadros repetidos, `capture_dxgi.cpp` con GDI de respaldo, y Calidad y FPS que funcionan;
  - `settings_ui.inc` y `access_ui.inc` en estilo Nébula, campo de contraseña con ojo;
  - `installation.cpp/.h`: instalación en `%LOCALAPPDATA%\Programs\Kairos Remote`, entrada de desinstalación y Run en HKCU, `/segundo-plano` e instancia única;
  - cuenta (motor `panel.cpp` lee `cuenta` y `nombre`);
  - `.exe` sin DLL; `empaquetar_produccion.py` deja los `.exe`.
- **Claude:**
  - la prueba `test_control.cpp`: cada espera dice en qué línea se agotó, y Ctrl+V se cuenta exactamente una vez;
  - Android:
    - `Panel.kt` y la sección Cuenta en `Ajustes.kt`;
    - `cuenta` en `Main.kt` y `Preferencias.kt`;
    - portapapeles automático en el visor (`Visor.kt`, `Sesiones.sincronizarPortapapeles`);
    - codificador con prioridad de tiempo real (`Pantalla.kt`), 20 FPS por defecto y versión 0.4.0;
  - documentación: `app_movil/README.md`, `despliegue/README.md` (`.exe` y clave de secretos) y este archivo.

Pruebas ejecutadas y resultado real (por partes, porque las dos instancias de Codex trabajaban en paralelo):
- **Panel:** `manage.py check` sin problemas; `makemigrations --check` sin cambios; `manage.py test`: «Ran 145 tests … OK (skipped=10)». Las 10 salteadas son las de Android, que corren aparte.
- **Android:** `app_movil\pruebas\probar.ps1` dio «28 pruebas, 0 fallas» y «Ran 10 tests … OK». `compilar.ps1` armó el APK 0.4.0.
- **Motor y app (4 presets):** configurar, compilar, ctest «100% tests passed, 0 tests failed out of 9» y `verificar-windows` OK (Vista o 7) en vista-x64, vista-x86, win7-x64 y win7-x86.
  - Codex midió 26,45 y después 29,98 FPS con VP8 1280x720 por TCP local, sin red real.
- **Prueba de control:** la de win7-x64 falló primero 4 veces seguidas: el Ctrl+V que espera al portapapeles no llegaba. Después de reconstruir con la prueba instrumentada pasó 7 veces seguidas. No se encontró una causa en el código; queda anotado por si vuelve a aparecer.
- No se corrió probar-todo de una sola vez en esta entrada.

Límites, riesgos o pendientes:
- La interfaz nueva de Windows no se vio en pantalla; tampoco se probó en equipos reales la instalación, el inicio con Windows ni el portapapeles entre dos PC.
- Sin un servicio de Windows no se ve la pantalla de inicio de sesión ni la de UAC.
- El `.exe` no está firmado: Windows SmartScreen puede advertir al abrirlo.
- Si se pierde `KAIROS_CLAVE_SECRETOS`, las contraseñas guardadas no se recuperan.

Próximo paso: pruebas del propietario con la 0.4.0 y correcciones. Después, el servicio de Windows.

## 040 · Claude · Play Protect: Android en dos APK y firma de producción
Pedido del usuario: Play Protect bloqueó la instalación del APK 0.4.0 («Aplicación bloqueada para proteger tu dispositivo»). «Solucioná y agregá la firma digital, y que funcione.»

Decisiones del propietario:
- Separar el control del teléfono (servicio de accesibilidad) en un complemento aparte: «Sí, separalo».
- Firmar con una clave de producción nueva.
- Se le explicó que la firma por sí sola no quita el bloqueo. Para quitarlo del todo hay que verificar a Grupo Kairos como desarrollador ante Google o publicar en Play: es un trámite del propietario.
- En Windows hace falta comprar un certificado de firma de código: también queda del lado del propietario.

Causa: Play Protect bloquea las apps que vienen de fuera de Play y piden accesibilidad cuando el desarrollador no está verificado. La firma de prueba no era la causa.

Cambios y archivos:
- **Complemento** `app_movil/control/`:
  - `AndroidManifest.xml` (paquete `ar.com.grupokairos.remote.control`, permiso de firma `ar.com.grupokairos.remote.permission.CONTROL`);
  - `Accesibilidad.kt` (movido desde la app; el texto copiado vuelve por mensaje);
  - `Control.kt` (`ServicioControl` con Messenger y la pantalla `Inicio`, con los pasos para activarlo);
  - `res/`.
- **App:**
  - `Complemento.kt` nuevo: estado, conexión durante la sesión con control y envío de acciones;
  - `Gestos.kt` suma `CodigoAccion`, que valida todo;
  - `Sesiones.kt`, `Ajustes.kt` («Complemento de control»: descargar o activar), `Compartir.kt` y `Main.kt`;
  - manifiesto sin accesibilidad, con `queries` y el permiso; versión 0.4.1 (versionCode 5).
- **Firma:**
  - `compilar.ps1` compila los dos APK y los firma con la clave de producción;
  - la crea la primera vez (RSA 3072, PKCS12, `CN=Grupo Kairos, O=Grupo Kairos, C=AR`, contraseña aleatoria cifrada con DPAPI);
  - `mostrar-clave-firma.ps1` muestra la contraseña para respaldarla.
- **Panel:**
  - Descargas ofrece `android` (`KairosRemote-android.apk`) y `android-control` (`KairosRemote-control-android.apk`) con su texto y «APK firmado por Grupo Kairos»;
  - la grilla se adapta a 4 paquetes;
  - prueba en `test_management.py`.
- **Docs:** `app_movil/README.md`, `despliegue/README.md`, `docs/PANEL.md` y este archivo.

Pruebas ejecutadas y resultado real:
- `compilar.ps1`: los 2 APK firmados con «Signer #1 certificate DN: CN=Grupo Kairos, O=Grupo Kairos, C=AR».
- `aapt2 dump`: la app tiene 0 referencias a accesibilidad y el complemento 3.
- `app_movil\pruebas\probar.ps1`: «30 pruebas, 0 fallas» y «Ran 10 tests … OK».
- `manage.py test`: «Ran 145 tests … OK (skipped=10)», más la prueba de descargas de Android con el complemento: OK.
- El motor no cambió (entrada 039: 4 presets OK).

Límites, riesgos o pendientes:
- Sin probar en un teléfono que Play Protect deje instalar la app sin accesibilidad. No queda ningún otro permiso de los que vigila (SMS, notificaciones, accesibilidad), pero la decisión es de Google.
- El complemento puede seguir bloqueado hasta la verificación de desarrollador; mientras tanto, apagar Play Protect un momento o usar `adb install`.
- Hay que desinstalar las versiones con la clave de prueba.
- Respaldar la clave de firma.

Despliegue (pedido del propietario: «Sí, publicala»):
- Respaldo `20261229-080438` en `/root/respaldos-kairosremote/` (16 tablas; commit previo d5c67ff).
- Panel en 6d29d86: sin migraciones, `check --deploy` solo con W005 y W021 (intencionales), gunicorn y relay activos, `/salud/` responde `{"estado": "ok"}`.
- Los dos APK subidos con `sha256sum -c` OK. `/descargas/android/` y `/descargas/android-control/` responden 200 con el mismo hash que el compilado local. La página muestra «Versión 0.4.1» y «Control de Android · complemento».
- `KairosRemote-prueba-android.*` (0.4.0, clave de prueba) queda en la carpeta de paquetes, pero producción ya no lo sirve.

Próximo paso: el propietario instala la 0.4.1 y el complemento y prueba. Después, la verificación de desarrollador ante Google y el certificado de Windows, que tramita el propietario.

## 041 · Claude (con ChatGPT/Codex) · Fluidez: acuse de video, puntero aparte y tasa adaptable
Pedido del usuario:
- Video del control entre dos PC: «el mouse del equipo remoto se mueve más lento o con retraso». Junto con eso, una lista de seis problemas (portapapeles, copiar y pegar el ID, firma de Windows, control en Android). Se le dio un listado priorizado y pidió empezar por el primero, la fluidez.
- Recordó que Windows debe ser compatible desde 7 SP1.
- Pegó un resumen de cómo lo resuelven otros programas: códec para pantalla, UDP, P2P y calidad adaptable.

Decisiones del propietario:
- Orden: un punto por vez, primero en Windows y después en las demás apps.
- Trabajar con Codex y publicar en main y en la VPS.
- Windows 7 SP1 o posterior: ya incluido en el requisito vigente (Vista SP2 a 11), que no se cambia.

Diagnóstico (antes de cambiar nada):
- **Video del propietario:** se ven dos flechas, la local y la remota atrasada, porque el puntero viajaba dentro de la imagen.
- **Relay:** guardaba hasta 3 MiB de video por técnico, unos 6 s a 4 Mb/s.
- **VP8:** usaba el búfer de tasa por omisión, que permite segundos de exceso.
- **Visor:** achicaba con HALFTONE en cada cuadro.
- **VPS:** en São Paulo, a unos 50 ms. Tiene 1 vCPU, carga de 1,6 y 1,7 GB de memoria en swap, compartidos con otros servicios.

Cambios y archivos:
- **Protocolo** (`motor/proto/kairos.proto`, `kairos.options`, `motor/PROTOCOLO.md`):
  - funciones negociadas `SessionRequest.features` (6) y `SessionAccept.features` (4), con `FEATURE_FLOW = 1`;
  - tramas 11 `VIDEO_ACK` y 12 `CURSOR`;
  - compatible con las apps 0.4.x, que nunca reciben las tramas nuevas.
- **Motor:**
  - `kairos.h` y `messages.cpp`: VideoAck y Cursor validados, funciones con los bits desconocidos descartados;
  - `capture_gdi.cpp`: `kr_capturer_draw_cursor` y `kr_capturer_cursor`, con la forma estándar de Windows;
  - `video_vp8.cpp`: búfer de 500/600/1000 ms, intra máximo de 300 % y `kr_encoder_set_bitrate` en vivo, sin fotograma clave;
  - versión 0.5.0.
- **App de Windows:**
  - `sesion.cpp`: pide y acepta el flujo; ventana de 2 cuadros sin acuse, con uno extra si pasan 1,5 s; puntero enviado al cambiar (cada 15 ms); clave periódica cada 20 s con flujo; ajuste de la tasa cada segundo (−30 % si la red frena, +15 % tras 3 s fluidos, mínimo 500 kb/s);
  - `sesion_ui.inc`: acuse al dibujar; puntero local con la forma remota sobre la imagen; el remoto se dibuja cuando el técnico no mueve el suyo; caché de la imagen escalada; escalado rápido en movimiento y HALFTONE 250 ms después;
  - `sesion.h`, `marca.rc` e `installation.cpp` en 0.5.0.
- **Relay** (Codex, revisado por Claude):
  - `relay/protocolo.py` y `relay/servidor.py`: negociación, reenvío de VIDEO_ACK al asistido y de CURSOR al técnico solo con flujo, 240 por segundo como máximo, CURSOR descartado con más de 256 KiB pendientes y cola de video de 768 KiB;
  - pruebas en `test_protocolo.py`, `test_servidor.py`, `test_control.py` y el nuevo `test_flujo.py`;
  - Claude adaptó `test_cliente_android.py`.
- **Pruebas del motor:**
  - `test_messages.cpp`: mensajes nuevos, casos inválidos y bytes idénticos a los de `relay/protocolo.py`;
  - `test_video.cpp`: tasa en vivo y puntero aparte;
  - `test_control.cpp`: con el relay simulado, el técnico pide el flujo, recibe CURSOR y envía VIDEO_ACK; el asistido manda 2 VIDEO sin acuse y 1 CURSOR, y sigue al recibir el acuse.
- **Docs:** `motor/PROTOCOLO.md`, `docs/PLAN-INTEGRACION.md`, `despliegue/README.md` (orden de actualización) y este archivo.

Pruebas ejecutadas y resultado real:
- Antes de cambiar nada, `scripts\probar-todo.ps1`: TODO OK (24 pasos).
- En la copia de trabajo:
  - `manage.py test relay`: «Ran 77 tests … OK (skipped=10)», sin el cliente Android, que corre en probar-todo;
  - win7-x64, vista-x86 y win7-x86: 9 de 9 pruebas, compatibles con vista y win7;
  - prueba de flujo en loopback: «flujo: 2 VIDEO sin acuse en 700 ms, 1 CURSOR».
- Después de los cambios, `scripts\probar-todo.ps1`:

```
Ran 158 tests in 24.264s
30 pruebas, 0 fallas
Ran 10 tests in 15.520s
OK (skipped=10)
OK     Registro SQLite de laboratorio (archivo)
OK     Registro central de laboratorio (archivo, npm test)
OK     Panel: PostgreSQL de desarrollo
OK     Panel: manage.py check
OK     Panel: migraciones al dia
OK     Panel: pruebas (manage.py test)
OK     Android: compilar APK (app_movil\compilar.ps1)
OK     Android: protocolo y cliente del relay (app_movil\pruebas\probar.ps1)
OK     Motor vista-x64 configurar
OK     Motor vista-x64 compilar
OK     Motor vista-x64 pruebas
OK     Motor vista-x64 compatible con vista
OK     Motor vista-x86 configurar
OK     Motor vista-x86 compilar
OK     Motor vista-x86 pruebas
OK     Motor vista-x86 compatible con vista
OK     Motor win7-x64 configurar
OK     Motor win7-x64 compilar
OK     Motor win7-x64 pruebas
OK     Motor win7-x64 compatible con win7
OK     Motor win7-x86 configurar
OK     Motor win7-x86 compilar
OK     Motor win7-x86 pruebas
OK     Motor win7-x86 compatible con win7
TODO OK
```

Límites, riesgos o pendientes:
- **Sin probar entre dos PC reales** ni en red real: la mejora de latencia no se midió de punta a punta, solo el mecanismo.
- **Las dos puntas deben tener la 0.5.0** para el flujo nuevo. Con una 0.4.x se usa el modo anterior, con la mejora del relay y del visor.
- **Formas de puntero propias** de una aplicación (no estándar) se muestran como flecha.
- **Android** todavía no usa el flujo.
- **UDP/P2P** queda como etapa aparte.

Despliegue (pedido del propietario):
- Respaldo `20261229-102250` (16 tablas; commit previo 6d29d86).
- Panel y relay en 0eb4e6d: sin migraciones, `check --deploy` solo con W005 y W021, servicios activos y `/salud/` ok.
- Dos equipos 0.4.0 se reconectaron solos al relay nuevo.
- Descargas sirve `KairosRemote-windows-x86.exe` y `-x64.exe` 0.5.0. Los hashes descargados coinciden con los locales (`ba4f9b50…` y `cd21a115…`).

Próximo paso: probar con dos PC; luego el flujo en Android y el punto 2 de la lista (portapapeles de texto y archivos).

## 042 · Claude (con ChatGPT/Codex) · Eliminar equipos, actualizar la instalada, «Mis equipos» y batería
Pedido del usuario:
- «Cuando marco del listado de equipos algún equipo para eliminar del historial y dejar liberado ese ID no lo elimina.»
- «Cuando pongo que instala la aplicación no lo instala y por ende… no lo inicia con Windows.»
- «Tampoco está para iniciar sesión y así poder ver todos los equipos asociados a esa cuenta»: estado, ID, copiar o conectar con doble clic, guardar y mostrar la contraseña, cuánto tiempo lleva en línea y batería o cargador.

Decisiones del propietario:
- Eliminar un equipo borra su historial y **libera el ID**. Reemplaza la reserva permanente de IDs eliminados de la entrada 039, que no había decidido el propietario.
- La baja sigue conservando el ID y el historial.

Diagnóstico:
- **Eliminar:**
  - en producción todos los equipos tienen sesiones;
  - `relay.Sesion` protege al equipo (`PROTECT`), así que el borrado fallaba con `ProtectedError` y el lote entero se cancelaba;
  - además, la migración 0008 reservaba para siempre los IDs eliminados.
- **Equipos repetidos en producción:**
  - CLAUDIOA-PC aparece 3 veces: dos altas 0.1.0 en el mismo milisegundo, de pruebas viejas;
  - moto g75 aparece 2 veces: al reinstalar con la firma nueva, Android cambió el identificador.
- **Instalar:**
  - si ya había una copia instalada, el `.exe` descargado abría la instalada (vieja) y se cerraba, así que nunca se actualizaba;
  - en esta PC la copia instalada y la clave Run estaban bien y la app arranca en segundo plano (probado);
  - riesgos encontrados y corregidos: un `.nuevo` sobrante bloqueaba toda instalación posterior; no se podía reemplazar una copia en uso; un fallo del acceso directo cancelaba la instalación; la marca de internet pasaba a la copia instalada.
- **Iniciar sesión:** ya existía en Ajustes (entrada 039), pero no había lista de equipos de la cuenta.

Cambios y archivos:
- **Panel y API** (Codex, revisado por Claude):
  - `dispositivos/vistas.py`: borra sesiones y equipos en una transacción;
  - migración `0009_presencia_y_liberacion_ids` (**irreversible**): el disparador ya no reserva IDs, se vacían las reservas, y se agregan `bateria`, `cargando` y `en_linea_desde`;
  - `servicios.py`: `en_linea_desde`;
  - `api/views.py` y `urls.py`: batería en el alta y la señal, `POST /api/v1/equipos` y `POST /api/v1/equipos/clave`;
  - plantillas `equipos.html`, `ficha.html`, `seleccion.html` y el nuevo `presencia.html`;
  - `panel.js` y `kairos.css`: aviso al copiar;
  - pruebas en `api/tests/test_equipos.py`, `test_presencia.py` y `dispositivos/tests`;
  - docs en `docs/PANEL.md`, `api/README.md` y `dispositivos/README.md`;
  - Claude agregó `Equipo.sistema_legible` («Android 16») con su prueba.
- **Instalación** (Claude):
  - `installation.cpp/.h`: versión del archivo (`version.dll`), `outdated()`, reemplazo de la copia en uso apartándola como `.viejoN`, limpieza, sin marca de internet, acceso directo opcional y una ubicación de prueba;
  - `principal.cpp`: pregunta si actualizar; avisa a la abierta, que se reinicia sola cuando no hay sesión (`reiniciarSiLibre`); con una 0.4.x abierta, pregunta si cerrarla;
  - `preferences.inc` ofrece instalar cuando la instalada es más vieja;
  - prueba nueva `kairos_install_tests` en `app_windows/tests/test_install.cpp`, en una carpeta y una clave del registro de prueba.
- **«Mis equipos» en Windows** (Codex, revisado por Claude):
  - `equipos.inc` nuevo;
  - `principal.cpp`, `home.inc` y `dialogs.inc`: página, diálogo de contraseña y pegar el ID;
  - `trabajador.cpp/.h`: pedidos en segundo plano, cada 15 s;
  - `motor/src/panel.cpp` y `kairos.h`: pedidos y lectura validada del JSON;
  - `inventario.cpp`: batería con `GetSystemPowerStatus`;
  - pruebas en `test_panel.cpp`, `test_ui.cpp` (capturas a 1366, 800, 150 % y 4K) y `test_app.cpp`.
- **Android:** `Main.kt` envía la batería y el cargador; versión 0.4.2 (versionCode 6).
- **Versiones:** Windows 0.5.1.

Pruebas ejecutadas y resultado real:
- **Base:** la corrida de la entrada 041 sobre el mismo commit (00e8410) dio TODO OK.
- **Copias de trabajo:**
  - panel: «Ran 173 tests … OK (skipped=10)»;
  - win7-x64 y vista-x86: 10 de 10. Codex vio fallar `app` e `instalacion` dentro de su sandbox, donde no anda DPAPI; fuera del sandbox pasan.
- **`kairos_install_tests`:**
  - instaló, reemplazó la copia mientras estaba en ejecución y limpió la apartada;
  - instaló desde un `.exe` con marca de internet y la copia quedó sin la marca;
  - inicio con Windows en la clave de prueba;
  - la instalación real de esta PC (0.4.0) no cambió.
- `scripts\probar-todo.ps1` con todo integrado:

```
Ran 174 tests in 24.839s
30 pruebas, 0 fallas
Ran 10 tests in 15.069s
OK (skipped=10)
OK     Registro SQLite de laboratorio (archivo)
OK     Registro central de laboratorio (archivo, npm test)
OK     Panel: PostgreSQL de desarrollo
OK     Panel: manage.py check
OK     Panel: migraciones al dia
OK     Panel: pruebas (manage.py test)
OK     Android: compilar APK (app_movil\compilar.ps1)
OK     Android: protocolo y cliente del relay (app_movil\pruebas\probar.ps1)
OK     Motor vista-x64 configurar
OK     Motor vista-x64 compilar
OK     Motor vista-x64 pruebas
OK     Motor vista-x64 compatible con vista
OK     Motor vista-x86 configurar
OK     Motor vista-x86 compilar
OK     Motor vista-x86 pruebas
OK     Motor vista-x86 compatible con vista
OK     Motor win7-x64 configurar
OK     Motor win7-x64 compilar
OK     Motor win7-x64 pruebas
OK     Motor win7-x64 compatible con win7
OK     Motor win7-x86 configurar
OK     Motor win7-x86 compilar
OK     Motor win7-x86 pruebas
OK     Motor win7-x86 compatible con win7
TODO OK
```

Despliegue (pedido del propietario):
- Respaldo `20261229-115541` (16 tablas; commit previo 0eb4e6d).
- Migración 0009 aplicada, panel y relay en 9be1045, servicios activos y `/salud/` ok.
- `POST /api/v1/equipos` sin token responde 401.
- Descargas: `.exe` 0.5.1 (`101d9cfa…` y `de219028…`) y APK 0.4.2 (`c3902a89…`), con los hashes descargados iguales a los locales. El complemento sigue en 0.4.1.
- Se borró de la VPS el APK viejo con la clave de prueba.

Límites, riesgos o pendientes:
- **Sin probar en equipos reales:** la actualización desde la 0.4.0 instalada, «Mis equipos» contra el panel de producción y la batería en una notebook o un teléfono.
- **La migración 0009 no tiene vuelta atrás.** Antes de aplicarla se hace el respaldo de la base.
- **Ver o guardar contraseñas desde la app** exige que la cuenta tenga `ver_contrasenas` o `change_equipo`, y queda registrado.
- **Android** todavía no tiene «Mis equipos».

Próximo paso:
- que el propietario descargue la 0.5.1, confirme que actualiza la instalada, inicie sesión y pruebe «Mis equipos»;
- después, «Mis equipos» en Android y los puntos que faltan de la lista de la entrada 041.

## 043 · Claude · Descargas: Windows 7 SP1 o posterior
Pedido del usuario: «En el panel web debe informar en cada versión, 32 y 64, que la compatibilidad es desde Windows 7 SP1 en adelante.»

Decisiones del propietario:
- Lo que se publica en Descargas es «Windows 7 SP1 o posterior».
- **No se cambió el requisito de compilación:** los ejecutables siguen siendo compatibles con Vista SP2 (docs/REQUISITOS.md, sin cambios), pero eso ya no se anuncia.

Cambios y archivos:
- `dispositivos/templates/dispositivos/descargas_cuerpo.html`:
  - el subtítulo de las dos tarjetas de Windows (32 y 64 bits) dice «Windows 7 SP1 o posterior»;
  - el texto de requisitos dice «Windows 7 SP1 o posterior (7, 8, 8.1, 10 y 11), en 32 y 64 bits».
- `dispositivos/tests/test_management.py`: las dos tarjetas lo informan y la página ya no menciona Vista.

Pruebas ejecutadas y resultado real:
- `manage.py test`: «Ran 174 tests … OK (skipped=10)».
- No se repitió `scripts\probar-todo.ps1`: solo cambiaron una plantilla y su prueba, y el C++ y Android son los de la entrada 042, que dio TODO OK.

Límites, riesgos o pendientes: ninguno nuevo.

Próximo paso: el de la entrada 042, que el propietario pruebe la 0.5.1 y «Mis equipos».

## 044 · Claude · Imagen pixelada, 60 FPS, escribir y pegar el ID, «Mis equipos» con todos los equipos
Pedido del usuario:
- «Que también se pueda subir a 60 FPS.»
- «Al iniciar sesión en una cuenta sigue sin aparecer los clientes o dispositivos vinculados o para vincular a esa cuenta; debe permitir que cuando se inicia sesión vincular ese ID de la aplicación a esa cuenta directamente.»
- Durante el trabajo: «empeoró todo, se ve todo pixelado» (con una captura), y «al escribir el ID se tilda y escribe lento, y si copio el ID y lo quiero pegar no lo pega».

Decisiones del propietario:
- 60 FPS como opción, además de 15, 20 y 30.
- Las cuentas del panel ven sus equipos y pueden vincular otros desde la app.

Diagnóstico:
- **Pixelado:** lo causaron dos cambios de la entrada 041.
  - El visor usaba el escalado rápido (COLORONCOLOR) mientras llegaban cuadros. Con una animación en la pantalla remota, como las ondas de la propia Kairos Remote, nunca volvía al suave y el texto quedaba serruchado.
  - La ventana fija de 2 cuadros sin acuse, con unos 100 ms de ida y vuelta por la VPS, limitaba a unos 20 FPS. Eso hacía que el ajuste de calidad bajara la tasa al mínimo de 500 kb/s.
- **Escribir el ID:** cada tecla redibujaba toda la ventana con GDI+. Medido con `kairos_ui_tests` (variable `KR_MEDIR_INICIO`): 80 ms a 1920×1040 y 240 ms a 3840×2100. Recortado a la tarjeta del ID, unos 10 a 16 ms.
- **Pegar:** el portapapeles solo viajaba si se copiaba **durante** la sesión. En la captura, el propietario escribía el ID dentro de la sesión, en la PC remota.
- **«Mis equipos»:**
  - el lector de la app aceptó la respuesta real de Django (se agregó como prueba);
  - la lista mostraba solo los equipos con la misma cuenta, y en producción la cuenta `gustavo` tenía solo FARMACIA04-PC y CLAUDIOA-PC;
  - iniciar sesión ya vinculaba el equipo propio.
- **Codex** se quedó sin cuota al empezar su parte (la API v2). Claude la hizo.

Cambios y archivos:
- **Visor** (`sesion_ui.inc`): siempre HALFTONE al achicar, con la caché de la imagen escalada de la entrada 041.
- **Flujo** (`sesion.cpp`):
  - se envía mientras el cuadro más viejo sin acuse tenga menos de 220 ms y haya menos de 8 en vuelo;
  - registro de los momentos de envío por secuencia;
  - prueba de flujo en `test_control.cpp` (entre 2 y 8 sin acuse; dio 7).
- **60 FPS:** `preferences.inc` (cuarta opción, que conserva los Ajustes guardados), validación en `sesion.cpp` y `app_movil/Preferencias.kt`.
- **Inicio** (`principal.cpp`):
  - `pintar` conserva el búfer y redibuja solo la zona inválida;
  - `invalidarEntrada` al escribir el ID.
- **Portapapeles** (`clipboard.inc`): el técnico envía lo que ya tenía copiado al empezar la sesión, con prueba en `test_control.cpp`.
- **API v2:**
  - `api/views.py` y `urls.py`: `{"version":2}` con todos los equipos para quien tiene `view_equipo`, más `vinculado` y `cuenta`;
  - `POST /api/v1/equipos/vincular`;
  - la clave de cualquier equipo para el personal;
  - `dispositivos/secretos.py`: `audit_link`;
  - pruebas en `api/tests/test_equipos_v2.py`.
- **Motor** (`panel.cpp`, `kairos.h`):
  - lista v2, `KR_DEVICE_LINK` y `KR_DEVICE_UNLINK`;
  - los campos desconocidos se saltean;
  - pruebas en `test_panel.cpp`, incluida la respuesta real de Django.
- **App:** `trabajador.*` y `equipos.inc` agregan «Vinculado» y el botón «Vincular» (captura revisada a 1366); `test_ui.cpp` también.
- **Versiones:** Windows 0.5.2; Android 0.4.3 (versionCode 7).
- **Docs:** `motor/PROTOCOLO.md`, `api/README.md`, `docs/PANEL.md` y este archivo.

Pruebas ejecutadas y resultado real:
- `manage.py test`: «Ran 181 tests … OK (skipped=10)».
- win7-x64: 10 de 10. Medición de Inicio: 80 ms completo y unos 10 ms recortado.
- `scripts\probar-todo.ps1`:

```
Ran 181 tests in 26.274s
30 pruebas, 0 fallas
Ran 10 tests in 14.993s
OK (skipped=10)
OK     Registro SQLite de laboratorio (archivo)
OK     Registro central de laboratorio (archivo, npm test)
OK     Panel: PostgreSQL de desarrollo
OK     Panel: manage.py check
OK     Panel: migraciones al dia
OK     Panel: pruebas (manage.py test)
OK     Android: compilar APK (app_movil\compilar.ps1)
OK     Android: protocolo y cliente del relay (app_movil\pruebas\probar.ps1)
OK     Motor vista-x64 configurar
OK     Motor vista-x64 compilar
OK     Motor vista-x64 pruebas
OK     Motor vista-x64 compatible con vista
OK     Motor vista-x86 configurar
OK     Motor vista-x86 compilar
OK     Motor vista-x86 pruebas
OK     Motor vista-x86 compatible con vista
OK     Motor win7-x64 configurar
OK     Motor win7-x64 compilar
OK     Motor win7-x64 pruebas
OK     Motor win7-x64 compatible con win7
OK     Motor win7-x86 configurar
OK     Motor win7-x86 compilar
OK     Motor win7-x86 pruebas
OK     Motor win7-x86 compatible con win7
TODO OK
```

Límites, riesgos o pendientes:
- **Sin probar en equipos reales:** la nitidez, los 60 FPS, la escritura del ID y el portapapeles entre dos PC. En esta PC la captura de pantalla para controlar la interfaz no respondió (imagen vacía), así que la app no se pudo manejar a mano.
- **60 FPS:** a 1080p consume bastante CPU en el equipo asistido; si no alcanza, el flujo baja los cuadros solo.
- **Android** sigue sin «Mis equipos» y sin el flujo nuevo.

Despliegue (pedido del propietario):
- Respaldo `20261229-141745`.
- Panel y relay en 0030ce3, sin migraciones, servicios activos y `/salud/` ok.
- Las rutas nuevas responden 401 sin token.
- Descargas: `.exe` 0.5.2 (`7b0bf280…` y `275cb054…`) y APK 0.4.3 (`fe24696e…`), con los hashes descargados iguales a los locales.

Próximo paso: que el propietario pruebe la 0.5.2 en dos PC (nitidez, 60 FPS, escribir y pegar el ID) y «Mis equipos» con su cuenta.

## 045 · Claude (con ChatGPT/Codex) · Permisos de «Mis equipos», agregar por ID, nitidez, pantalla completa, Ocultar y Ajustes
Pedido del usuario (con capturas de Ajustes y «Mis equipos»):
- «Muestra todos los equipos de todos los usuarios y solo debe mostrar los equipos de cada usuario; solo los administradores pueden ver todos si lo desean, y a qué usuario y cliente están asignados.»
- «En la aplicación no hay ninguna opción para agregar ese ID del equipo a ese usuario en su cuenta.»
- «La calidad sigue siendo demasiado mala, todo pixelado… que se vea bien, como si estuviera directamente en ese dispositivo… que se pueda colocar a pantalla completa.»
- En Ajustes: «con qué nombre desea que figure el dispositivo» y «el botón aplicar cambios, y ahí recién que guarde».
- En el aviso de conectado: «aparte del botón finalizar, que esté el botón ocultar, y que después de 5 segundos se oculte automáticamente».
- «El portapapeles (copiar y pegar) ya funcionó.»

Decisiones del propietario: las de arriba. Administrador = superusuario o rol «Administrador»; el rol Técnico ve solo lo suyo.

Diagnóstico de la imagen:
- En la captura del propietario, el equipo **controlado** (FARMACIA04-PC) seguía en 0.5.1, con la ventana de 2 cuadros.
- Además, con la pantalla quieta no se enviaba nada: quedaba para siempre la calidad del primer cuadro.
- El codificador salteaba los bloques sin cambios (`STATIC_THRESHOLD 1`) y usaba `cpu_used -14`, el más rápido y el de peor imagen.

Cambios y archivos:
- **API** (`api/views.py`, `api/tests/test_equipos_v2.py`):
  - `_admin()` (superusuario o rol Administrador);
  - `{"version":2}` devuelve solo los propios; con `"todos": true` un administrador ve todos, y si mandó `todos` la respuesta agrega `administrador` (la 0.5.2 sigue recibiendo el formato de la 044);
  - vincular un equipo de otra cuenta, solo un administrador (si no, `409 vinculado_a_otra_cuenta`);
  - la clave de un equipo ajeno, solo un administrador.
- **Motor:**
  - `kairos.h` y `panel.cpp`: `KR_DEVICE_LIST_ALL` y `reply.admin`, con pruebas en `test_panel.cpp`;
  - `video_vp8.cpp`: `cpu_used -8`, cuantizador entre 2 y 52, sin umbral estático, intra hasta 600 % y 4 particiones.
- **App:**
  - `equipos.inc`: botón «Ver todos» o «Solo los míos» para administradores, «Usuario: …» en esa vista, «Agregar … a mi cuenta» al escribir un ID completo y mensajes para 403, 404 y 409;
  - `trabajador.*`: `ListAll` y el nombre elegido en cada señal;
  - `sesion.cpp`: con la imagen quieta, 6 cuadros de refinamiento (a partir de 120 ms, cada 90 ms); tasa mínima del ajuste de 1 Mb/s;
  - `preferences.inc`: Equilibrada 8, Alta 14 y Ahorro 3 Mb/s (antes 4, 8 y 1,8); `sesion.h`: 8 Mb/s por omisión;
  - `sesion_ui.inc`:
    - pantalla completa (botón en la barra o F11; la barra aparece al llevar el mouse arriba y sus clics no van al otro equipo);
    - aviso con «Ocultar», que se achica a una pastilla «Controlado · Mostrar» a los 5 s (si el mouse no está encima) y vuelve con un clic; el indicador nunca desaparece del todo.
- **Ajustes** (Codex, revisado por Claude):
  - `preferences.inc`, `settings_ui.inc` y `dialogs.inc`: borrador, barra «Aplicar cambios / Descartar», confirmación al salir y «Nombre de este equipo» (hasta 64 caracteres);
  - el `.ini` en UTF-16 con BOM, conservando los ajustes anteriores;
  - `inventario.*`: `nombre_visible()`;
  - pruebas en `test_ui.cpp` y `test_app.cpp`.
- **Pruebas:** `test_control.cpp` (cuadros de refinamiento y margen de la prueba de flujo) y `test_ui.cpp` (tasas nuevas).
- **Versión:** Windows 0.5.3. Android sin cambios (0.4.3).

Pruebas ejecutadas y resultado real:
- `manage.py test api`: «Ran 48 tests … OK».
- win7-x86 y win7-x64: 10 de 10.
- `kairos_control_tests`, 3 corridas: «flujo: 7 VIDEO sin acuse», «pantalla quieta: 6 cuadros de refinamiento» y OK.
- `--fps`: «VP8 1280x720 TCP local: 90 intervalos, 30.03 FPS» con `cpu_used -8`, en 32 bits.
- `scripts\probar-todo.ps1`:

```
Ran 182 tests in 25.537s
30 pruebas, 0 fallas
Ran 10 tests in 14.907s
OK (skipped=10)
OK     Registro SQLite de laboratorio (archivo)
OK     Registro central de laboratorio (archivo, npm test)
OK     Panel: PostgreSQL de desarrollo
OK     Panel: manage.py check
OK     Panel: migraciones al dia
OK     Panel: pruebas (manage.py test)
OK     Android: compilar APK (app_movil\compilar.ps1)
OK     Android: protocolo y cliente del relay (app_movil\pruebas\probar.ps1)
OK     Motor vista-x64 configurar
OK     Motor vista-x64 compilar
OK     Motor vista-x64 pruebas
OK     Motor vista-x64 compatible con vista
OK     Motor vista-x86 configurar
OK     Motor vista-x86 compilar
OK     Motor vista-x86 pruebas
OK     Motor vista-x86 compatible con vista
OK     Motor win7-x64 configurar
OK     Motor win7-x64 compilar
OK     Motor win7-x64 pruebas
OK     Motor win7-x64 compatible con win7
OK     Motor win7-x86 configurar
OK     Motor win7-x86 compilar
OK     Motor win7-x86 pruebas
OK     Motor win7-x86 compatible con win7
TODO OK
```

Límites, riesgos o pendientes:
- **Sin probar en dos PC reales:** la nitidez, la pantalla completa, el aviso que se achica y los Ajustes nuevos. La captura de pantalla para manejar la app no anda en esta PC.
- **Las dos puntas en 0.5.3:** la nitidez depende del equipo que envía.
- **Uso de CPU:** `cpu_used -8` usa más que `-14`. En PCs muy viejas el flujo baja los cuadros solo.
- **Android** no tiene todavía pantalla completa ni «Mis equipos».

Próximo paso: actualizar todas las PC a 0.5.3 y probar.

## 046 · Claude · Resolución dinámica según la red (y respuesta sobre WebRTC, UDP y Coturn)
Pedido del usuario:
- Compartió una recomendación sobre WebRTC/UDP, H.264 o VP8 de baja latencia, captura de regiones cambiadas, Coturn (STUN/TURN), escalado de resolución, FPS adaptativos y control de congestión, con los datos de la VPS (KVM 1: 1 núcleo, 4 GB, 4 TB de tráfico, São Paulo).
- Pidió: «que cuando conecta detecte según la velocidad de internet del dispositivo qué tecnología utilizar para que la imagen no sea pixelada, esté en tiempo real y fluida», sin romper nada de lo demás de la VPS.

Decisiones del propietario: ninguna nueva.

Comparación con lo que ya existía:
- Video con compresión entre cuadros: VP8 desde la entrada 031.
- Captura: Desktop Duplication (DXGI) en Windows 8 o posterior y GDI en 7.
- La VPS solo reenvía, sin recomprimir.
- Ajuste de la tasa según la red: entradas 041 y 044.
- FPS adaptativos: sin cambios no se envía nada, con cuadros de refinamiento desde la entrada 045.
- **Faltaba el escalado de resolución:** es lo que agrega esta entrada.
- **UDP, P2P y Coturn quedan como etapa aparte:** necesitan un transporte nuevo, compatible con Vista y 7 y con cifrado propio. Instalar Coturn en la VPS antes de que las apps lo usen no cambiaría nada, así que no se tocó la VPS para eso.

Cambios y archivos:
- `app_windows/src/escala.h` (nuevo):
  - `medida` calcula 100, 75 o 50 %, en pares y con un mínimo de 64 px;
  - `achicar` promedia por área, separable y en punto fijo de 32 bits;
  - `Selector` baja enseguida si la tasa sostenida no alcanza para el nivel y sube de a uno tras 5 s.
- `app_windows/src/sesion.cpp`:
  - el selector se evalúa cada segundo, junto con el ajuste de tasa;
  - se codifica al tamaño elegido, reabriendo el codificador con fotograma clave;
  - el cambio de imagen y el puntero se siguen midiendo sobre la captura completa.
- `motor/tests/test_control.cpp`:
  - pruebas de `medida`, `achicar` (tablero, degradado, relleno y casos inválidos) y del selector;
  - prueba de punta a punta: con 1 Mb/s, el primer cuadro sale a 1280 px y después a 640;
  - medición del costo.
- `motor/PROTOCOLO.md` y este archivo.
- **Versión:** Windows 0.5.4.

Pruebas ejecutadas y resultado real:
- `kairos_control_tests` en win7-x64 y win7-x86: «escalado: primer cuadro 1280 px, después 640 px» y OK.
- Costo de achicar 1920×1080: 19,5 ms al 75 % y 10,3 ms al 50 % en 64 bits; 32,5 y 17,2 ms en 32 bits. Solo se usa con red lenta, cuando los FPS ya son bajos.
- `scripts\probar-todo.ps1`:

```
Ran 182 tests in 25.644s
30 pruebas, 0 fallas
Ran 10 tests in 14.898s
OK (skipped=10)
OK     Registro SQLite de laboratorio (archivo)
OK     Registro central de laboratorio (archivo, npm test)
OK     Panel: PostgreSQL de desarrollo
OK     Panel: manage.py check
OK     Panel: migraciones al dia
OK     Panel: pruebas (manage.py test)
OK     Android: compilar APK (app_movil\compilar.ps1)
OK     Android: protocolo y cliente del relay (app_movil\pruebas\probar.ps1)
OK     Motor vista-x64 configurar
OK     Motor vista-x64 compilar
OK     Motor vista-x64 pruebas
OK     Motor vista-x64 compatible con vista
OK     Motor vista-x86 configurar
OK     Motor vista-x86 compilar
OK     Motor vista-x86 pruebas
OK     Motor vista-x86 compatible con vista
OK     Motor win7-x64 configurar
OK     Motor win7-x64 compilar
OK     Motor win7-x64 pruebas
OK     Motor win7-x64 compatible con win7
OK     Motor win7-x86 configurar
OK     Motor win7-x86 compilar
OK     Motor win7-x86 pruebas
OK     Motor win7-x86 compatible con win7
TODO OK
```

Límites, riesgos o pendientes:
- **Sin probar en una red real lenta.**
- **Android** como equipo asistido todavía no escala ni usa el flujo nuevo.
- **UDP/P2P:** etapa propia, después de lo que pidió el propietario.

Despliegue: la 0.5.3 se publicó en la entrada 045 (respaldo `20261229-154947`; `.exe` `3fdc2fe6…` y `e8f6f751…`). La 0.5.4 solo cambia la app: el repositorio de la VPS se actualizó a 414fabd, sin reiniciar servicios, y Descargas sirve los `.exe` 0.5.4 (`5862bb06…` y `837c4895…`), con los hashes descargados iguales a los locales.

Próximo paso: probar 0.5.4 entre dos PC, con una de ellas en una red lenta (por ejemplo, datos del celular).

## 047 · Claude (con ChatGPT/Codex) · Actualización automática, FPS automáticos y panel personalizable por rol
Pedido del usuario:
- Volvió a compartir la recomendación de WebRTC, Coturn, escalado, FPS adaptativos y GCC, con los datos de la VPS.
- «Que cuando conecta detecte según la velocidad de internet qué tecnología utilizar.»
- «FPS 10 o 15 sin movimiento y 30 o 60 automáticamente, o en Ajustes de manera manual.»
- «En Ajustes, comprobar nueva versión, así uno de manera manual también puede actualizar el programa en caso que no se haya actualizado de manera automática.»
- «Que Versiones solo aparezca para los administradores… o en la configuración de tipo de usuarios todo lo que está en el panel, si se desea mostrar o no y lo que dice cada apartado… el panel totalmente personalizable dependiendo del tipo de usuario.»
- «Si Codex se queda sin tokens, fijate hasta dónde quedó y continuá todo desde Claude.»

Decisiones del propietario:
- Las de arriba.
- La comprobación automática queda encendida por omisión y se puede apagar.

Diagnóstico: en la captura de «Versiones» ningún equipo tenía la 0.5.4 (había 0.4.0, 0.5.0, 0.5.1 y 0.5.2). Las mejoras de imagen no llegaban porque nadie actualizaba: lo resuelve la actualización automática.

Cambios y archivos:
- **API** (`api/views.py`, `urls.py`, `README.md` y `tests/test_actualizacion.py`): `POST /api/v1/actualizacion` y `/descargar`.
- **Motor:**
  - `kairos.h` y `panel.cpp`: `kr_panel_build_update_request`, `kr_panel_parse_update_info` (versión, SHA-256 de 64 hexadecimales, tamaño de hasta 12 MB; los campos nuevos se saltean) y `kr_panel_parse_update_file`;
  - Content-Length de hasta 8 cifras;
  - pruebas en `test_panel.cpp`.
- **Codificador** (`video_vp8.cpp`): el pts sale del reloj real, así el control de tasa acierta con FPS variables.
- **App de Windows:**
  - `installation.*`: `install_from`;
  - `trabajador.*`: `processUpdate` busca, descarga por TLS 1.3, verifica el SHA-256 con BCrypt (Vista o posterior) y que la versión del archivo sea más nueva, instala y avisa a la ventana, que se reinicia cuando no hay sesión (mecanismo de la entrada 042);
  - la búsqueda automática solo actualiza la copia instalada en uso; la manual también instala una portable;
  - `check_update` y `set_auto_update`;
  - `preferences.inc` y `settings_ui.inc`: «Acerca de» con «Solo actualizar a mano» y «Comprobar ahora» con su estado, y la quinta opción de FPS «Automático · hasta 60»;
  - `sesion.h` y `sesion.cpp`: `autoFps`, 60 FPS si hubo entrada en los últimos 3 s (`GetLastInputInfo`, que incluye la del técnico) y 15 en reposo;
  - `CMakeLists.txt`: bcrypt;
  - prueba en `test_ui.cpp`.
- **Panel por rol** (Codex):

- `proyecto/panel.py`: catálogo único de las 9 secciones (nombre, descripción, URL, ícono y permiso) y `section_required` para las vistas;
  - `dispositivos/models.py` y la migración `0010_secciones_panel`: visibilidad por rol y textos globales. Los roles existentes quedan así: Administrador ve todo; Técnico y Supervisor no ven Versiones, Gestor de IDs, Configuración, Usuarios ni Roles;
  - `usuarios/`: interruptores en el formulario de rol y la página «Personalizar panel» (nombre del menú y descripción de cada sección, con Restablecer);
  - menú dinámico en `templates/base.html` y `encabezado_seccion.html`;
  - 403 en las vistas ocultas (`dispositivos/`, `relay/vistas.py`); Descargas sigue pública para quien no inició sesión;
  - pruebas: «Ran 196 tests … OK (skipped=10)» en la base de Codex;
  - Claude revisó el control de acceso y vio en local el formulario de rol y «Personalizar panel».

- **Versión:** Windows 0.5.5.

Sobre la tecnología según la velocidad, en esta versión ya se adaptan solos:
- la tasa de bits, según cuánto tarda en llegar la confirmación de cada cuadro;
- la resolución (100, 75 o 50 %);
- los cuadros por segundo: el flujo frena si la red no da, más los FPS automáticos.

UDP y P2P (Coturn) siguen como etapa aparte; la VPS no se tocó para eso.

Pruebas ejecutadas y resultado real:
- `manage.py test api`: «Ran 50 tests … OK».
- win7-x64 y win7-x86: 10 de 10.
- La prueba de video en esta PC: «pantalla 1920x1080: captura 20.8 ms, codificacion 11.4 ms por fotograma».
- `scripts\probar-todo.ps1`:

```
Ran 196 tests in 27.221s
30 pruebas, 0 fallas
Ran 10 tests in 14.872s
OK (skipped=10)
OK     Registro SQLite de laboratorio (archivo)
OK     Registro central de laboratorio (archivo, npm test)
OK     Panel: PostgreSQL de desarrollo
OK     Panel: manage.py check
OK     Panel: migraciones al dia
OK     Panel: pruebas (manage.py test)
OK     Android: compilar APK (app_movil\compilar.ps1)
OK     Android: protocolo y cliente del relay (app_movil\pruebas\probar.ps1)
OK     Motor vista-x64 configurar
OK     Motor vista-x64 compilar
OK     Motor vista-x64 pruebas
OK     Motor vista-x64 compatible con vista
OK     Motor vista-x86 configurar
OK     Motor vista-x86 compilar
OK     Motor vista-x86 pruebas
OK     Motor vista-x86 compatible con vista
OK     Motor win7-x64 configurar
OK     Motor win7-x64 compilar
OK     Motor win7-x64 pruebas
OK     Motor win7-x64 compatible con win7
OK     Motor win7-x86 configurar
OK     Motor win7-x86 compilar
OK     Motor win7-x86 pruebas
OK     Motor win7-x86 compatible con win7
TODO OK
```

Límites, riesgos o pendientes:
- **Actualización automática sin probar de punta a punta:** se probaron cada pieza (API, lectura de la respuesta, instalación en uso de la entrada 042) y la compilación. Se va a ver con la primera versión posterior a 0.5.5, porque las 0.5.4 y anteriores no tienen esta función: esta vez hay que instalar a mano.
- **Sin probar en dos PC reales.**
- **Android** sin cambios.

Despliegue (pedido del propietario):
- Respaldo `20261229-172204` (16 tablas).
- Migración `dispositivos.0010` aplicada. En producción, Administrador ve las 9 secciones; Técnico y Supervisor ven Equipos, Clientes, Sesiones y Descargas.
- Panel y relay en e6e5969, servicios activos y `/salud/` ok.
- `/api/v1/actualizacion` sin token responde 401.
- Descargas sirve los `.exe` 0.5.5 (`a71bede2…` y `6308bd66…`), con los hashes descargados iguales a los locales.

Próximo paso: el propietario instala la 0.5.5 a mano en cada PC (por última vez). Desde ahí se actualizan solas.

## 048 · Claude (con ChatGPT/Codex) · Imagen nítida y fluida, «Agregar este equipo» y ventana liviana

Pedido del usuario: con los dos equipos en la misma red wifi la imagen sigue pixelada y lenta; los equipos aparecen en la cuenta de cualquiera que inició sesión, sin botón para agregar el equipo; la app es pesada y lenta al navegar. Tener en cuenta lo averiguado (WebRTC, UDP, Coturn, FPS adaptativos). Actualizar main y la VPS.

Decisiones del propietario: ninguna nueva. Se interpretó «registrar el equipo en la cuenta» como un paso explícito, separado de iniciar sesión.

Diagnóstico (medido, no supuesto):
- **Visor:** StretchDIBits con HALFTONE costaba 28,6 ms por cuadro al achicar 1920x1080 a 1728x972 en esta PC. El acuse sale después de dibujar, así que el equipo asistido creía que la red estaba saturada.
- **Ajuste de tasa:** bajaba un 30 % cada vez que la ventana frenaba más de un tercio de las vueltas, hasta 1000 kb/s. Con esa tasa, la resolución dinámica (046) pasaba al 50 % y el texto quedaba borroso para siempre.
- **Fotogramas clave automáticos:** VP8 metía uno cada 10 s de cuadros, más el periódico de 20 s, y cada uno borraba lo refinado.
- **Refinamiento inútil:** el cursor de texto que titila contaba como cambio y reiniciaba el refinamiento.
- **Límite de calidad ignorado:** el modo de contenido de pantalla de VP8 pisaba el cuantizador máximo (pedido 10, usado 48; se midió con libvpx directo).
- **Red del usuario:** en la VPS, la conexión de subida del equipo asistido llegó a ~540 ms de retardo de recepción.
- **Cuenta:** iniciar sesión en la app escribía `Equipo.cuenta`. Los 4 equipos de gustavo eran PC donde gustavo inició sesión; no hubo ninguna vinculación explícita en producción.
- **Ventana principal:** Inicio se redibujaba entero (~80 ms) con cada cambio de hover.

Cambios y archivos:
- `app_windows/src/flujo.h` (nuevo): control de tasa con el retardo de cada cuadro, su mínimo y los bytes confirmados (ver PROTOCOLO.md). La ventana usa el plazo de la ruta. Sin acuses durante 4 s, el cuadro siguiente va como fotograma clave.
- `app_windows/src/sesion.cpp`:
  - resolución completa siempre, salvo más de 4,2 Mpx;
  - refinamiento en 3 pasos (normal, cuantizador 24, cuantizador 12);
  - un cambio de hasta 40 filas no reinicia el refinamiento;
  - con flujo, sin fotogramas clave periódicos.
- `app_windows/src/reescalar.h` (nuevo): escalador bilineal SSE2 con versión en C y promedio 2x2 para reducir a menos de 0,6.
- `sesion_ui.inc`:
  - el visor usa una sección DIB y un búfer persistente;
  - un cuadro nuevo invalida solo la imagen;
  - la barra muestra «ancho×alto · Mbps · FPS».
- Otros archivos de la app y del motor:
  - `sesion.h`: `ViewerFrame.bytes`;
  - `escala.h`: sin el Selector;
  - `trabajador.*`: `DeviceAction::Unlink`.
- Motor:
  - `kr_encoder_set_quality`, que apaga el modo de contenido de pantalla mientras dura el tope;
  - `kf_mode = VPX_KF_DISABLED`;
  - versión 0.5.6.
- Panel y API:
  - `Equipo.sesion_cuenta` y migración `dispositivos.0011`, que pasa los vínculos de inicio de sesión a sesión iniciada;
  - `api/views.py`: autenticación con `sesion_cuenta`; el propio equipo se puede agregar y ver su contraseña;
  - la ficha muestra «Sesión en la app»;
  - `api/README.md`.
- Codex (`principal.cpp`, `home.inc`, `equipos.inc`, `settings_ui.inc`, `preferences.inc`, `test_ui.cpp`):
  - cachés de fondo, piezas, fuentes y mediciones de texto;
  - hover con repintado parcial;
  - «Agregar este equipo a mi cuenta» / «Quitar» en Mis equipos y Ajustes → Cuenta, botón «Agregar» junto al buscador y lista vacía.
  - Claude reemplazó su baja por HTTPS propia por `DeviceAction::Unlink` del trabajador.

Pruebas ejecutadas y resultado real:
- **Django:** 201 pruebas OK, entre ellas `api/tests/test_cuenta_048.py` y la migración 0011 en `test_migracion_clientes`.
- **Mediciones** (impresas por las pruebas, win7-x64):
  - visor: achicar 1920x1080 a 1728x972 cuesta 4,6 ms (3,9 ms en vista-x86), antes 28,6 con HALFTONE;
  - refinamiento a 1 Mb/s de texto 1280x720: error medio de 7,98 a 2,02;
  - con 1 Mb/s la resolución queda en 1280 px (antes bajaba a 640);
  - control de tasa: con 400 ms de cola baja de 8000 a 6800 kb/s y no se derrumba;
  - Codex: Inicio 86 → 13 ms, Mis equipos 79 → 19 ms, hover 82 → 1,6 ms.
- **VP8 1080p con una ventana que se mueve:** codificar 16 ms y decodificar 12 ms por cuadro.
- **scripts\probar-todo.ps1:**
```
OK     Registro SQLite de laboratorio (archivo)
OK     Registro central de laboratorio (archivo, npm test)
OK     Panel: PostgreSQL de desarrollo
OK     Panel: manage.py check
OK     Panel: migraciones al dia
OK     Panel: pruebas (manage.py test)
OK     Android: compilar APK (app_movil\compilar.ps1)
OK     Android: protocolo y cliente del relay (app_movil\pruebas\probar.ps1)
OK     Motor vista-x64 configurar / compilar / pruebas / compatible con vista
OK     Motor vista-x86 configurar / compilar / pruebas / compatible con vista
OK     Motor win7-x64 configurar / compilar / pruebas / compatible con win7
OK     Motor win7-x86 configurar / compilar / pruebas / compatible con win7
TODO OK
```

Límites, riesgos o pendientes:
- **Sin probar con dos PC reales ni en una red lenta real.** La barra del visor ahora muestra lo que llega para diagnosticar.
- **Refinamiento pesado en redes lentas:** el último paso puede pesar 100-250 KB con mucho texto, hasta ~1 s en una red de 2 Mb/s, una sola vez con la pantalla quieta.
- **Conexión directa en la misma red (LAN) y UDP/WebRTC no implementados:** siguen pasando por la VPS (TCP + TLS).
- **Primer dibujo en frío** de la ventana: ~0,5 s (Codex; sin cambios).
- **Android sin cambios.**

Próximo paso: el propietario prueba la 0.5.6 con dos PC y manda una captura de la barra del visor.

Despliegue (pedido del propietario):
- Respaldo `20261229-195111` (18 tablas).
- Migración `dispositivos.0011_sesion_cuenta` aplicada. Ningún equipo quedó agregado a una cuenta. Los 4 donde inició sesión gustavo figuran con «sesión: gustavo».
- Panel y relay en 671aa36: servicios activos, `/salud/` ok y `/api/v1/actualizacion` sin token responde 401.
- Descargas sirve los `.exe` 0.5.6 (`1fdd3cbc…` x86 y `66d31485…` x64), con los hashes descargados iguales a los locales.
- Las PC con 0.5.5 instalada deberían actualizarse solas (a los 90 s de abrir o cada 6 h): es la primera prueba real de la actualización automática.

## 049 · Claude (con ChatGPT/Codex) · Panel: crear, modificar y eliminar, y diseño «Órbita»
Pedido del usuario: «que en el panel web se pueda crear, modificar o eliminar las cosas que se pueden hacer, por ejemplo usuarios, equipos, roles, clientes, etc. Controlá y resolvelo, y mejorá el diseño haciéndolo más moderno, elegante, profesional y futurista».
Decisiones del propietario: ninguna nueva.
Cambios y archivos:
- **Revisión:**
  - Clientes ya se podían crear, editar y eliminar.
  - Faltaba eliminar usuarios, roles y borradores de Versiones.
  - Los equipos solo se eliminaban por lote, y no se podía elegir desde el panel la cuenta a la que está agregado un equipo.
- **Codex (copia aparte, revisada por Claude):**
  - `usuarios/views.py` y `urls.py`: `usuario_eliminar` y `rol_eliminar`, solo por POST, con confirmación y permisos nuevos `auth.delete_user` y `auth.delete_group`.
  - Reglas: nadie se elimina a sí mismo, no se elimina al último superusuario activo y un rol propio no se elimina si con eso se pierde el acceso a Usuarios o Roles.
  - Mi cuenta: edición de nombre, apellido y correo (`editar_datos`).
  - `dispositivos/`:
    - `equipment_delete` desde la ficha, con la misma transacción que el borrado por lote;
    - campo «Cuenta a la que está agregado» en la ficha;
    - acciones por lote «Agregar a una cuenta» y «Quitar de la cuenta»;
    - `draft_delete` en Versiones, paginada;
    - botón Eliminar en la edición de clientes.
  - Migración `0012_permisos_eliminar`: da los dos permisos nuevos solo al rol Administrador que ya edita usuarios. `apps.py` ya no vuelve a crear los roles iniciales en cada migrate.
  - `relay/vistas.py`: el Gestor de IDs guarda solo sus campos, sin pisar la señal del relay.
  - Pruebas: `usuarios/tests/test_eliminacion.py` y `dispositivos/tests/test_crud.py`.
- **Claude:**
  - Diseño «Órbita» en `static/panel/kairos.css`:
    - fondo casi negro con aurora;
    - menú y cabecera flotantes de vidrio con borde en degradado, y ruta en la cabecera (`templates/base.html`);
    - indicadores con halo, botones con destello, tablas con cabecera en mono;
    - estilo global de `dialog` y la clase `zona-peligro`;
    - línea de escaneo en Ingresar.
  - Ventanas de confirmación con `data-abrir` (`static/panel/panel.js`, `usuarios/templates/usuarios/eliminar.html` y Versiones), en lugar de los desplegables dentro de las filas.
  - En la ficha, «Cuenta» al lado de «Cliente» y «Sin especificar» en Tipo de equipo.
  - Guía de interfaz 049.
Pruebas ejecutadas y resultado real:
- `manage.py test usuarios dispositivos api relay proyecto --keepdb`: `Ran 219 tests … OK (skipped=10)`.
- Revisión en el navegador local (1440×900 y 375×812): Equipos, ficha, Clientes, Roles, Usuarios, Gestor de IDs, Descargas e Ingresar. Se eliminó de punta a punta un usuario creado para la prueba y se abrió la selección por lote con cuenta. Los usuarios de prueba se borraron al terminar.
- `probar-todo.ps1`:
  - Primera corrida: FALLA en «Panel: pruebas» porque PostgreSQL de desarrollo perdió un archivo WAL. Al reiniciarlo quedó trabado en el apagado («could not rename … Permission denied»), así que se detuvo en modo inmediato.
  - Segunda corrida:
```
OK     Registro SQLite de laboratorio (archivo)
OK     Registro central de laboratorio (archivo, npm test)
OK     Panel: PostgreSQL de desarrollo
OK     Panel: manage.py check
OK     Panel: migraciones al dia
OK     Panel: pruebas (manage.py test)      Ran 219 tests … OK (skipped=10)
OK     Android: compilar APK (app_movil\compilar.ps1)
Falla el cliente Android contra el relay  (OperationalError: server closed the connection unexpectedly)
```
  - La falla vino de PostgreSQL de desarrollo, que en ese momento también usaba Codex desde otra copia (entrada 050). Esta entrada no toca Android, el relay ni el motor. La corrida completa se repite en la entrada 050.
Límites, riesgos o pendientes: los motores de Windows no se volvieron a compilar en esta entrada, porque no cambiaron. La migración 0012 ya no recrea roles iniciales que se hayan eliminado.
Próximo paso: entrada 050 (Windows en la bandeja al cerrar y Android al nivel de Windows).

## 050 · Claude (con ChatGPT/Codex) · Windows en la bandeja al cerrar, Android al nivel de Windows y herramientas para USB
Pedido del usuario:
- «quiero que la aplicación de Windows, una vez que se ejecute, si se cierra quede minimizada, así como TeamViewer y AnyDesk, así se puede seguir conectado»;
- qué más se puede incorporar, a partir de AnyDesk, TeamViewer, RustDesk y Remotto;
- «ahora hacé lo mismo con Android, así como está Windows»;
- «publicá todo en la VPS y en Descargas»;
- que Android SDK platform-tools, Java SDK y Gradle queden accesibles para Codex, para probar las apps en su celular por USB.

Decisiones del propietario: ninguna nueva (pidió explícitamente la instalación de las herramientas y la publicación).

Cambios y archivos:
- **Claude · Windows 0.5.7:**
  - `app_windows/src/principal.cpp`:
    - ícono de bandeja siempre presente, con el ID en la descripción y menú Abrir, Copiar mi ID y Salir;
    - WM_CLOSE oculta la ventana si está activada «Seguir disponible al cerrar», con un aviso la primera vez (`trayNotice`);
    - «Salir» pide confirmación si hay una sesión en curso;
    - el ícono vuelve con `TaskbarCreated`.
  - `preferences.inc`: opción `closeToTray` en Seguridad, activada por omisión.
  - `settings_ui.inc`: las secciones con cuatro opciones reparten la altura.
  - Pruebas en `motor/tests/test_ui.cpp`: opción activada por omisión, texto del ícono, y cerrar con el ícono oculta sin destruir la ventana.
  - Versión 0.5.7 en `marca.rc`, `motor/CMakeLists.txt`, `installation.cpp` y `test_install.cpp`. Actualizado `app_windows/README.md`.
- **Codex (copia aparte, revisada e integrada por Claude) · Android 0.5.0:**
  - `ServicioRemoto.kt` y `Registro.kt`: espera por omisión, presencia en segundo plano, notificación con Abrir y Salir, y `stopWithTask=false`.
  - `Flujo.kt`, `Pantalla.kt`, `Visor.kt`, `Relay.kt`, `Protocolo.kt` y `Sesiones.kt`: FEATURE_FLOW, VIDEO_ACK, CURSOR, control de tasa como `flujo.h` y estadísticas en la barra.
  - `MisEquipos.kt`, `Equipos.kt`, `Panel.kt` y `Ajustes.kt`: Mis equipos y vinculación explícita.
  - `Actualizaciones.kt` y `Paquete.kt`: consulta a mano y cada 6 h (JobService), SHA-256, proveedor propio de solo lectura para el APK e instalador con confirmación.
  - `compilar.ps1` escribe `KairosRemote-android.version`. `api/views.py` acepta `android`.
  - Pruebas: `app_movil/pruebas/` y `api/tests/test_actualizacion.py`.
- **Claude · herramientas:**
  - Gradle 9.9.4 (services.gradle.org, 10/12/2026, SHA-256 oficial verificado `b2e94884…9f9b`) en `%LOCALAPPDATA%\KairosRemote\herramientas\gradle-9.9.4`.
  - Variables del usuario: `JAVA_HOME` (JDK 17.0.21), `ANDROID_HOME` y `ANDROID_SDK_ROOT` (`D:\Android\Sdk`), y en el PATH `platform-tools` (adb 37.0.3) y Gradle.
  - `scripts/android-usb.ps1` y `scripts/Probar Android por USB.cmd`.
  - Documentado en `docs/HERRAMIENTAS.md`, `scripts/README.md` y `AGENTS.md`.

Pruebas ejecutadas y resultado real:
- `probar-todo.ps1` con Windows y Android integrados: `TODO OK` (24 pasos). Panel `Ran 223 tests … OK`; Android `40 pruebas, 0 fallas` y `Ran 12 tests … OK` contra el relay; motores vista y win7, x86 y x64: `100% tests passed … out of 10` cada uno, compatibles con Vista y 7.
- `scripts/android-usb.ps1` y la documentación se escribieron después de esa corrida (no cambian código probado): el analizador de PowerShell no informa errores y sin celular conectado avisa «No hay ningún celular conectado».
- Gradle: `gradle --version` → 9.9.4 con el JVM 17.0.21.

Límites, riesgos o pendientes:
- **Sin probar en equipos reales:** la bandeja de Windows en un escritorio real (en esta PC corre la 0.5.6 instalada) y todo Android en un teléfono (notificación, Salir, MediaProjection, fluidez, Mis equipos e instalación de la actualización).
- Android 7 a 9 sigue sin sesiones por TLS 1.3.
- El complemento de control queda en 0.4.1.

Próximo paso: el propietario prueba Android por USB y Windows 0.5.7. Después: transferencia de archivos, acceso sin supervisión como servicio de Windows y conexión directa en la misma red.


Despliegue (pedido del propietario):
- Panel 049 en 58b6876: respaldo `20261229-233742` (18 tablas), migración `dispositivos.0012_permisos_eliminar` aplicada. Solo se reinició gunicorn (el relay no cambió). `/salud/` ok.
- Entrada 050 en c95680e: respaldo `20261230-004734` (18 tablas), sin migraciones. Solo se reinició gunicorn por el cambio de `/api/v1/actualizacion`; el relay no se reinició. `/salud/` ok, y `/api/v1/actualizacion` sin token responde 401.
- Descargas sirve Windows 0.5.7 (`f0fa7194…` x86 y `fe8bcf21…` x64), Android 0.5.0 (`46b64720…`) y el complemento de control 0.4.1 (`e9e6d6f8…`). Los hashes de lo descargado desde afuera coinciden con los locales.
- Las PC con 0.5.5 o 0.5.6 deberían pasar solas a la 0.5.7. Los celulares con 0.4.x hay que actualizarlos a mano una vez, porque recién la 0.5.0 trae «Buscar actualizaciones».

## 051 · Claude (con ChatGPT/Codex) · Alcance por usuario en el panel, Windows 0.6.0 (archivos, chat y nota) y firewall de la VPS
Pedido del usuario:
- «colocar para cerrar sesión desde Mis equipos»;
- revisar por qué de Windows a Android no conecta y por qué un usuario habilitado no ve eliminar equipos;
- sumar a Windows, sin romper nada, transferir archivos, servicio sin supervisión, reinicio, P2P, chat y nota, varios monitores, modo privacidad, Ctrl+Alt+Supr, sonido y bloquear;
- «así como los equipos están enlazados al usuario, también los clientes que se crean en cada usuario; solo los administradores pueden ver todos los equipos y usuarios … controlá eso también en el panel web».

Decisiones del propietario: ninguna nueva. Las funciones grandes se hacen por etapas (A en esta entrada) para no romper lo que funciona.

Cambios y archivos:
- **VPS:**
  - La VPS se reinició sola el 29/12 a las 23:50 UTC. Al volver arrancó `firewalld` (zona `public`), que no tenía el 8443/TCP, y ninguna app podía conectarse al relay («Conectando con el servicio de sesiones…»).
  - Se agregó `8443/tcp` en tiempo de ejecución y en la configuración permanente, sin `--reload`, para no tocar Docker. Antes se hizo una copia de `public.xml` en `/root/respaldos-kairosremote/`.
  - Enseguida se conectaron 183 986 321 y 190 841 082. Documentado en despliegue/README.md.
- **Panel, «Eliminar» que no aparece:** no era una falla. El usuario gustavo tiene el rol Técnico, que no incluye `delete_equipo` ni `dar_baja_equipo`. Se comprobó que el editor de roles guarda esos permisos.
- **Claude · Windows · Cerrar sesión en Mis equipos:** botón «Cerrar sesión» (`equipos.inc`, id 17), con pruebas en `test_ui.cpp`.
- **Claude · panel, alcance por usuario:**
  - `dispositivos/alcance.py`: `es_admin`, `equipos`, `clientes`, `sesiones` y `cuentas`.
  - `Cliente.propietario` (migración `0013_cliente_propietario`): los existentes quedan vacíos.
  - Aplicado en:
    - Equipos (tablero, listado y filtros), ficha, contraseñas, baja, eliminar y lote;
    - Clientes (listado, edición, eliminar y lote; solo el administrador ve y cambia el «Usuario dueño»);
    - Sesiones, Gestor de IDs y Versiones.
  - Un usuario común solo agrega equipos a su propia cuenta.
  - Pruebas nuevas en `dispositivos/tests/test_alcance.py`. Se adaptaron las anteriores, que daban por hecho que un Técnico veía todo.
- **Codex (sin cuota a mitad del trabajo, sin informe) y Claude, que revisó, terminó e integró · Windows 0.6.0:**
  - Protocolo: `FEATURE_FILES` = 2 y `FEATURE_CHAT` = 4; tramas `CHAT` (13) y `FILE` (14); permiso `KR_PERM_FILES` = 8.
  - Relay: reenvía chat y archivos solo con la función negociada y el permiso concedido, con una cola propia para no frenar el video.
  - App:
    - `transfer.h` y `transfer_worker.inc`: nombres validados, `Descargas\Kairos Remote` sin sobrescribir, límites y SHA-256;
    - `session_tools.inc`: chat, progreso, «Abrir carpeta» y nota;
    - arrastrar y soltar en el visor, botones en el visor y en la barra del asistido.
  - `Sesion.nota` (`relay/migrations/0005_sesion_nota`), `POST /api/v1/sesiones/nota` (solo el técnico de la sesión), nota visible en Sesiones.
  - Pruebas: `motor/tests/test_transfer.cpp`, `relay/tests/test_herramientas.py` y `api/tests/test_nota.py`.
  - Versión 0.6.0.

Pruebas ejecutadas y resultado real: `probar-todo.ps1` → `TODO OK` (24 pasos). Panel `Ran 237 tests … OK`; Android `40 pruebas, 0 fallas` y `Ran 12 tests … OK`; los cuatro motores `100% tests passed … out of 11`, compatibles con Vista y 7. Antes de esa corrida, PostgreSQL de desarrollo se cayó dos veces por el bloqueo de los WAL y se reinició en modo inmediato.

Límites, riesgos o pendientes:
- Archivos, chat y nota sin probar entre dos PC reales.
- Android no tiene todavía archivos ni chat (los botones se ocultan cuando el otro extremo es Android).
- Reiniciar el relay corta las sesiones en curso, que se reconectan solas.

Próximo paso: el propietario prueba la 0.6.0 y asigna dueño a los clientes existentes. Después, la etapa B.


Despliegue (pedido del propietario), en 0bd040e:
- Respaldo `20261230-024613` (18 tablas). Migraciones `dispositivos.0013_cliente_propietario` y `relay.0005_sesion_nota` aplicadas.
- Se reiniciaron gunicorn y el relay (el relay cambió): las sesiones en curso se cortaron y las apps se reconectan solas. Servicios activos, `/salud/` ok, el 8443 responde con TLS 1.3 y sigue en firewalld. `/api/v1/sesiones/nota` sin token responde 401.
- Descargas sirve Windows 0.6.0 (`d17de496…` x86 y `ce241c1d…` x64), con los hashes de lo descargado iguales a los locales. Android sigue en 0.5.0.

## 052 · Claude (con ChatGPT/Codex) · Windows 0.7.0: varios monitores, modo privacidad, bloquear y cerrar sesión
Pedido del usuario: «Sí, arrancá» (etapa B propuesta al cerrar la entrada 051).
Decisiones del propietario: ninguna nueva.
Cambios y archivos (Codex, en una copia aparte; revisado e integrado por Claude):
- `app_windows/src/desktop.inc` (nuevo): monitores (`EnumDisplayMonitors`, hasta 16, revisión para descartar elecciones viejas, `WM_DISPLAYCHANGE`), modo privacidad en un hilo propio (cubierta con `SetWindowDisplayAffinity` cargada dinámicamente y verificada desde la compilación 19041, ganchos `WH_KEYBOARD_LL` y `WH_MOUSE_LL` que descartan lo no inyectado, vigilancia de 5 s, se apaga en el escritorio seguro o al cambiar los monitores) y acciones de sistema (`LockWorkStation` y `ExitWindowsEx(EWX_LOGOFF)`).
- `motor/src/capture_gdi.cpp`: captura de una región del escritorio virtual. `control.h`: coordenadas sobre el escritorio virtual. `sesion.cpp` y `sesion_ui.inc`: selector, botón Privacidad, menús Sistema y Opciones (en anchos chicos). `preferences.inc`: opción `privacyMode`, activada por omisión.
- Protocolo: mensaje `Desktop`, tramas 15 a 17, funciones 8, 16 y 32. El relay controla sesión, dirección, funciones, permiso de control, índices, tamaño y frecuencia (`relay/protocolo.py`, `relay/servidor.py`).
- Pruebas: `test_control.cpp` (vigilancia real con cubierta simulada, reactivación y apagado), `test_messages.cpp`, `test_ui.cpp`, `test_video.cpp` y `relay/tests/test_herramientas.py`. Versión 0.7.0.
Pruebas ejecutadas y resultado real: `probar-todo.ps1` → `TODO OK` (24 pasos). Panel `Ran 239 tests … OK`; Android `40 pruebas, 0 fallas` y `Ran 12 tests … OK`; los cuatro motores `100% tests passed … out of 11`, compatibles con Vista y 7. En la copia de Codex, `app` e `instalacion` fallaban por DPAPI («error de Windows 2») también con la 0.6.0; en la copia principal pasan.
Límites, riesgos o pendientes:
- Sin probar con dos PC ni con dos monitores reales. No se ejecutaron un bloqueo ni un cierre de sesión de Windows de verdad.
- La pantalla negra requiere Windows 10 2004 o posterior.
- Después de «Bloquear», el técnico no puede escribir la contraseña hasta que exista el servicio de Windows (etapa C).
Próximo paso: el propietario prueba la 0.7.0. Después, la etapa C (servicio de Windows: inicio de sesión, ventanas de permisos de administrador, Ctrl+Alt+Supr, reinicio y reconexión).


Despliegue (pedido del propietario), en 7c8e07d:
- Respaldo `20261230-042553` (18 tablas), sin migraciones.
- Se reiniciaron gunicorn y el relay (el relay cambió): las sesiones en curso se cortaron y las apps se reconectan solas. Servicios activos, `/salud/` ok, el 8443 responde con TLS 1.3 y sigue en firewalld.
- Descargas sirve Windows 0.7.0 (`d4c73ce2…` x86 y `b7a36252…` x64), con los hashes de lo descargado iguales a los locales.


## 053 · Claude (con ChatGPT/Codex) · Windows 0.8.0: varias conexiones a la vez y pestañas
Pedido del usuario: permitir conectarse a varios equipos al mismo tiempo, en cadena (desde un equipo controlado conectarse a otro) y sin restricción; cada conexión en una pestaña dentro del programa principal, con el nombre del equipo, como AnyDesk. Primera de cuatro etapas acordadas (0.8.0 pestañas y varias conexiones; 0.8.1 portapapeles directo; 0.8.2 gestor de archivos de dos paneles; 0.8.3 archivos por portapapeles), cada una probada y publicada por separado.
Decisiones del propietario: aprobó la lista y el orden de las cuatro etapas («Sí, arrancá»).
Cambios y archivos (Codex, en una copia aparte; revisado e integrado por Claude):
- Protocolo: HELLO campo 4 `capabilities` (`KR_CAP_MULTI_SESSION = 1`) y SESSION_ACCEPT campo 5 (nombre del equipo, puesto por el relay tras aceptar y solo para técnicos multisesión). `motor/proto/kairos.proto`, `kairos.options`, `motor/include/kairos/kairos.h`, `motor/src/messages.cpp`, `relay/protocolo.py`, `motor/PROTOCOLO.md`.
- Relay (`relay/servidor.py`): `Conexion.sesiones` (conjunto) y `Conexion.multi`. Sin la capacidad, una sesión como antes; con ella, hasta 16 (`MAX_SESIONES_POR_CONEXION`), sin repetir el par técnico→receptor. Límites de INPUT, flujo y escritorio por sesión, con un techo por conexión de 4 veces el anterior. La desconexión termina todas las sesiones de esa conexión. Pruebas nuevas en `relay/tests/test_multi.py`.
- Windows 0.8.0: `sesion.cpp/.h` con una colección de sesiones (captura, codificador, decodificador, flujo, archivos, chat, entrada y portapapeles por sesión; privacidad con vigilancia por técnico); `tabs.inc` (tira de pestañas) y `notice.inc` (barra del asistido con varios técnicos) nuevos; visor como ventana hija por sesión en `sesion_ui.inc`; cambios en `principal.cpp`, `home.inc`, `equipos.inc`, `session_tools.inc`, `transfer_worker.inc`, `desktop.inc`, `clipboard.inc`. Versión en `marca.rc`, `motor/CMakeLists.txt`, `installation.cpp` y `test_install.cpp`.
- Pruebas: `motor/tests/test_ui.cpp` (pestañas, 800 × 600, 150 %, atajos, barra con 3 técnicos), `test_control.cpp` (relay simulado con dos pedidos y uno entrante, cierre selectivo, entrada aislada, dos técnicos con privacidad), `test_messages.cpp`.
- Documentación: `app_windows/README.md`, `relay/README.md`, `docs/PLAN-INTEGRACION.md`, sección «053 · Pestañas» de `diseno_kairos_remote/GUIA-INTERFAZ.md` con vistas previas en `diseno_kairos_remote/ventanas/053-*.png`.
Pruebas ejecutadas y resultado real: antes de empezar, el último `probar-todo.ps1` (sobre 7c8e07d, sin cambios de código después) dio `TODO OK`. Con lo integrado, `probar-todo.ps1` → `TODO OK` (24 pasos). Panel `Ran 250 tests … OK`; Android `40 pruebas, 0 fallas` y `Ran 12 tests … OK`; los cuatro motores `100% tests passed, 0 tests failed out of 11`, compatibles con Vista y 7. En la copia de Codex, `app` e `instalacion` fallaron por DPAPI («error de Windows 2»), como en 051 y 052; en la copia principal pasan. Durante el trabajo de Codex el PostgreSQL de desarrollo entró en recuperación y volvió solo.
Límites, riesgos o pendientes:
- Sin probar con dos o tres PC reales: A→B→C, dos técnicos en un equipo, dos visores, CPU y memoria con varias capturas, pantalla completa, DPI, bandeja, reconexión y notas; tampoco contra Windows 0.7.0 y Android 0.5.0 reales (sí con el relay simulado y las pruebas de Android).
- Cada sesión del asistido tiene su propia captura y codificador: con varios técnicos se multiplica el uso de CPU.
- La reconexión desde la pestaña no conserva la contraseña escrita a mano.
Próximo paso: 0.8.1, portapapeles directo de texto e imágenes (Ctrl+C / Ctrl+V entre los equipos, en los dos sentidos, con permiso de control y opción «Permitir portapapeles»).

Despliegue (pedido del propietario: cada etapa se publica al terminarla), en 718b48c:
- Respaldo `20261231-150402` (18 tablas), sin migraciones.
- Se reiniciaron gunicorn y el relay (el relay cambió): las sesiones en curso se cortaron y las apps se reconectan solas (3 equipos reconectados en los primeros minutos, sin errores en el registro del relay). Servicios activos, `/salud/` ok, el 8443 responde con TLS 1.3 y sigue en firewalld.
- Descargas sirve Windows 0.8.0 (`e87f89a2…` x86 y `ca14c3d1…` x64), con los hashes de lo descargado iguales a los locales. Android sigue en 0.5.0.


## 054 · Claude (con ChatGPT/Codex) · Inventario ampliado, contraseñas, actualizaciones e historial (Windows 0.8.1, Android 0.5.1)
Pedido del usuario: (1) en la ficha del equipo, número de parte, versión y arquitectura del sistema operativo, versión de Office, versión de Kairos Remote y si inicia con Windows o Android; poder ver la contraseña en todo el panel. (2) La contraseña de acceso configurada en la app debe guardarse en el panel y poder verse; actualización automática cada 6 h sin sesión en Windows y Android; «comprobar actualización» en la bandeja; en Descargas, versión y fecha de actualización; en Acerca de, historial de versiones con fecha y hora.
Decisiones del propietario: ninguna nueva (los pedidos son suyos). La 0.8.1 pasó a ser esta entrega; el portapapeles directo queda para después de la 055.
Cambios y archivos:
- Panel: `Equipo.numero_serie`, `numero_parte`, `office`, `inicio_automatico` y `office_legible` (migración 0014); la API de alta y señal los valida; ficha y formulario; `api/views.py` `access_password` (`/api/v1/equipo/clave-acceso`, token del equipo, hasta 128 bytes, 20 por hora, auditoría sin la clave en `secretos.audit_device_password`); `static/panel/ver-clave.js` y estilos; íconos `i-ojo-no`, `i-etiqueta`, `i-documento`; Descargas con la fecha del archivo (`package_date`).
- Windows 0.8.1 (Claude y Codex): `inventario.cpp` (SMBIOS tipo 1 con `GetSystemFirmwareTable` cargada en tiempo de ejecución; Office desde los desinstalables de 32 y 64 bits, sin componentes ni «.proof»); `kr_hardware` con serie, parte, Office e inicio; `kr_panel_build_access_password_request`; contraseña pendiente cifrada con DPAPI junto con la prueba en `acceso.bin` (`identidad.cpp`) y reintentos de 30 s a 30 min (`trabajador.cpp`); búsqueda automática solo sin sesiones (`leer_sesiones`), reintento a los 10 min; «Buscar actualizaciones» en la bandeja con globo; `changelog.h` y `changelog_ui.inc` (historial en Acerca de con rueda).
- Android 0.5.1 (Codex): `inicio_automatico` en la señal; contraseña al panel con pendiente cifrada en el Keystore; `PackageInstaller` con `USER_ACTION_NOT_REQUIRED` (API 31+), `UPDATE_PACKAGES_WITHOUT_USER_ACTION`, receptores `ResultadoInstalacion` y `Reemplazo` (`MY_PACKAGE_REPLACED`); `Historial.kt` en Acerca de.
- Pruebas nuevas: `api/tests/test_api.py` (inventario ampliado y clave de acceso), `usuarios/tests/test_usuarios.py` (ojo), `dispositivos/tests/test_management.py` (fecha en Descargas), `motor/tests/test_panel.cpp`, `app_windows/tests/test_app.cpp` (SMBIOS, Office, contraseña pendiente), `motor/tests/test_ui.cpp` (historial), `app_movil/pruebas`.
- Documentación: `docs/PANEL.md`, `docs/PLAN-INTEGRACION.md`, `app_windows/README.md`, `app_movil/README.md`, sección 054 de `GUIA-INTERFAZ.md`.
Pruebas ejecutadas y resultado real: `probar-todo.ps1` → `TODO OK` (24 pasos). Panel `Ran 256 tests … OK`; Android `45 pruebas, 0 fallas` y `Ran 12 tests … OK`; los cuatro motores `100% tests passed, 0 tests failed out of 11`, compatibles con Vista y 7. En esta PC el inventario real dio Office «Microsoft Office Profesional Plus 2019 - es-es (16.0.17425.20146)» y serie y parte vacías (la placa Gigabyte informa «Default string»). Se vieron en el navegador la ficha y el ojo del ingreso y del formulario, y en las vistas previas el historial y el diálogo de acceso. Una primera corrida de `probar-todo` quedó trabada en `DROP DATABASE` por el problema conocido del PostgreSQL de desarrollo («could not rename file pg_wal… Permission denied»); se cortó, se hizo `pg_ctl stop -m immediate`, la recuperación tardó unos 15 minutos y la segunda corrida terminó bien. Codex se quedó sin cuota al final de las dos partes; Claude terminó Windows (pruebas de interfaz y de DPAPI, filtro «.proof», documentación).
Límites, riesgos o pendientes:
- Sin probar en equipos reales: el envío de la contraseña al panel, el globo de la bandeja, la búsqueda que espera a que no haya sesión y, en Android, la instalación sin confirmación (solo Android 12+ y a partir de la segunda actualización hecha por la app) y el reinicio de la espera tras actualizar.
- Las contraseñas de acceso configuradas antes de esta versión no se pueden subir (el equipo solo guardaba la prueba).
- La copia portátil de Windows sigue sin actualizarse sola (solo avisa).
- El PostgreSQL de desarrollo sigue con archivos `pg_wal` bloqueados: conviene que el propietario excluya `%LOCALAPPDATA%\KairosRemote` del antivirus.
Próximo paso: 055 (gestor de archivos de dos paneles, ajustes remotos, chat nuevo y chat antes de conectar).

Despliegue (pedido del propietario: cada etapa se publica al terminarla), en e32aa38:
- Respaldo `20261231-182550` (18 tablas). Migración `dispositivos.0014_inventario_ampliado` aplicada.
- Se reiniciaron gunicorn y el relay: las sesiones en curso se cortaron y las apps se reconectan solas (3 equipos reconectados, sin errores en el registro). Servicios activos, `/salud/` ok, el 8443 responde con TLS 1.3 y sigue en firewalld. `/api/v1/equipo/clave-acceso` sin token responde 401; el ingreso carga `ver-clave.js`.
- Descargas sirve Windows 0.8.1 (`40a4d27f…` x86 y `317dc24c…` x64) y Android 0.5.1 (`ecd08323…`), con fecha de actualización y hashes de lo descargado iguales a los locales. El complemento de control sigue en 0.4.1 (no se volvió a subir).


## 055 · Claude (con ChatGPT/Codex) · Gestor de archivos, ajustes remotos, chat nuevo y chat previo (Windows 0.8.2)
Pedido del usuario: (1) gestor de archivos como el de AnyDesk (captura de referencia) pero moderno y con la esencia de Kairos; (2) ver y cambiar todos los ajustes del equipo conectado desde la barra de la sesión, sin que el otro vea lo que se configura; (3) chat más intuitivo para ambas partes, con colores de Kairos; (4) chat con el ID antes de conectar, que si no se responde vuelva a aparecer encima de todo cada 5 minutos, sin impedir la conexión; (5) en el chat del cliente, solo el nombre de quien escribe (sin ID) con una marca de verificado, nombre personalizable en Ajustes. «No quites ni rompas nada.»
Decisiones del propietario: los ajustes sensibles (contraseña de acceso, inicio con Windows, Seguridad, Privacidad y política de actualización) se cambian desde la sesión **sin aviso** en el equipo asistido (opción elegida entre «con aviso breve», «sin aviso» y «solo consulta»); queda registro en Sesiones del panel. Diseño de Claude para la marca de verificado: la pone el relay solo si la app del emisor tiene iniciada la sesión de un usuario activo del panel; sin marca se muestra «SIN VERIFICAR · ID» para evitar suplantaciones.
Cambios y archivos:
- Gestor (Codex A): ops FILE 8 a 17 y 20 con `path` y `job` (`FEATURE_FILEMANAGER = 64`), validación de rutas (sin UNC, relativas, flujos alternativos, dispositivos ni reanálisis), Papelera con `SHFileOperationW`; `file_browser.inc`, `file_input.inc`, `file_manager.inc`, `file_paint.inc`, `file_window.inc`; `transfer.h`, `transfer_worker.inc`; relay y pruebas (`test_herramientas.py`, `test_transfer.cpp` con unión NTFS, `test_control.cpp` con el asistido simulado).
- Chat y ajustes (Codex B): tramas 18 SETTINGS y 19 PRECHAT, capacidad `KR_CAP_PRECHAT = 2`, función 128; `chat_ui.inc`, `remote_settings.inc`; relay con conversaciones en memoria, límites y `test_chat_settings.py`.
- Claude: integración de A y B (conflictos en `kairos.h`, `protocolo.py`, `PROTOCOLO.md`, `sesion_ui.inc`, pruebas); ajustes sensibles editables y operación ACCESS (`KR_SETTINGS_ACCESS`, `applyRemoteAccess`, diálogo «Acceso del equipo remoto»); registro `Sesion.ajustes_remotos` (migración `relay.0006_sesion_ajustes_remotos`, `basedatos.registrar_ajustes`, Sesiones del panel); nombre en el chat (`Prechat.name`/`verified`, `SessionRequest.chat_name`/`verified`, `basedatos.verificado`, Ajustes → Privacidad → «Nombre en el chat», `set_chat_name`); cabecera del chat con marca o «SIN VERIFICAR · ID»; versión 0.8.2 e historial.
- Documentación: `motor/PROTOCOLO.md`, `app_windows/README.md`, `relay/README.md`, `docs/PLAN-INTEGRACION.md`, `GUIA-INTERFAZ.md` (055) y vistas previas `diseno_kairos_remote/ventanas/055-*.png`.
Pruebas ejecutadas y resultado real: `probar-todo.ps1` → `TODO OK` (24 pasos). Panel `Ran 267 tests … OK`; Android `45 pruebas, 0 fallas` y `Ran 12 tests … OK`; los cuatro motores `100% tests passed, 0 tests failed out of 11`, compatibles con Vista y 7. Se revisaron las vistas previas del gestor, el chat (verificado y sin verificar), los ajustes remotos (General, Pantalla, Seguridad) y Privacidad. Codex B se quedó con cuota; Codex A la agotó en la compilación final (sus pruebas parciales pasaban). En sus copias `app` e `instalacion` fallaban por DPAPI; en la principal pasan.
Límites, riesgos o pendientes:
- Sin probar con dos PC reales: transferencias en ambos sentidos con carpetas grandes y conflictos, la Papelera remota, los ajustes remotos (incluida la contraseña que se sube al panel), el chat en ambos lados, el chat previo con la ventana encima de todo y el recordatorio real a los 5 minutos con la app en la bandeja, y la marca de verificado con un técnico con sesión iniciada.
- Android no tiene gestor nuevo, ajustes remotos ni chat previo (el botón avisa «no disponible»).
- La marca de verificado no certifica el nombre elegido: indica que quien escribe tiene un usuario activo del panel.
Próximo paso: el propietario prueba la 0.8.2 entre dos PC. Después, portapapeles directo de texto e imágenes y archivos por portapapeles.


Despliegue (pedido del propietario: cada etapa se publica al terminarla), en 1e2480e:
- Respaldo `20261231-205827` (18 tablas). Migración `relay.0006_sesion_ajustes_remotos` aplicada.
- Se reiniciaron gunicorn y el relay: las sesiones en curso se cortaron y las apps se reconectan solas (5 equipos reconectados, sin errores en el registro). Servicios activos, `/salud/` ok, el 8443 responde con TLS 1.3 y sigue en firewalld.
- Descargas sirve Windows 0.8.2 (`5f11dea0…` x86 y `7e545219…` x64), con hashes de lo descargado iguales a los locales. Android sigue en 0.5.1.


## 056 · Claude · Correcciones de la 0.8.2 (Windows 0.8.3)
Pedido del usuario (con capturas): el chat sin conexión no manda mensajes; el diseño del chat es muy grande y la barra de título clara queda mal, sin ícono; el chat de cada conexión debe quedar anexado a su pestaña; dejó de andar copiar y pegar con el mouse o el teclado sin el gestor (sin tocar el gestor, que funciona perfecto); cambiar «Controlado · Mostrar» por «Recibiendo Asistencia Técnica · Mostrar Opciones»; la contraseña de acceso sigue sin cargarse en el panel; ventana de fin de conexión más moderna y cómoda, registrada en el panel con fecha y hora por equipo. «No rompas nada; al terminar actualizá el repositorio y la VPS sin romper los demás proyectos.»
Decisiones del propietario: ninguna nueva.
Cambios y archivos:
- `sesion.cpp`: `send_prechat` aceptaba solo mensajes sin nombre (regla anterior al nombre del chat de la 055); ahora rechaza solo la marca de verificado. `test_control.cpp` fijaba la regla vieja: actualizado.
- `chat_ui.inc`: `kairosWindowFrame` (barra oscura con `DwmSetWindowAttribute` 20/19 cargada en tiempo de ejecución e ícono de la app), ventana 400 × 500, `chatIcon` en la cabecera, chat de la sesión del técnico anclado al visor (`dock`, `attach`, `place`, `dockedWidth`, X para cerrarlo), `takePrechatHistory` para pasar el chat previo a la pestaña al conectarse. `sesion_ui.inc`: la imagen deja libre el ancho del chat anclado; `NoteWindow` (registro de la asistencia con etiquetas y detalle; el diálogo 220 se dibuja con Nébula). `session_tools.inc`, `tabs.inc` (contraseña de la conexión guardada en el panel con `requestDevices(DeviceAction::Save)` cuando el equipo la acepta y borrada de la memoria), `notice.inc` (texto y ancho de la pastilla).
- Panel: «Historial de asistencias» en la ficha del equipo (`dispositivos/vistas.py`, `ficha.html`, estilos) y `dispositivos/tests/test_asistencias.py`.
- Versión 0.8.3 e historial; documentación en `app_windows/README.md`, `docs/PANEL.md`, `GUIA-INTERFAZ.md` (056) y `ventanas/056-registro.png`.
Pruebas ejecutadas y resultado real: `probar-todo.ps1` → `TODO OK` (24 pasos). Panel `Ran 269 tests … OK`; Android `45 pruebas, 0 fallas` y `Ran 12 tests … OK`; los cuatro motores `100% tests passed, 0 tests failed out of 11`, compatibles con Vista y 7. Vista previa del registro de la asistencia revisada.
Límites, riesgos o pendientes:
- El portapapeles de archivos (Ctrl+C / Ctrl+V y soltar sobre el visor de forma directa) queda para la 0.8.4: en la 0.8.2 soltar archivos sobre el visor pasó a abrir el gestor; nunca existió copiar archivos por el portapapeles. El texto del portapapeles (037) no se tocó.
- Sin probar con dos PC: el chat anclado (tamaño, foco, teclado), el paso del chat previo a la pestaña, la barra oscura en Windows 10/11, el guardado de la contraseña al conectarse (requiere la sesión del panel en la app del técnico y permiso para cambiar equipos) y el registro nuevo.
Próximo paso: 0.8.4, copiar y pegar archivos directo (encargo 057 para Codex).


Despliegue (pedido del propietario), en 995a998:
- Respaldo `20261231-225713` (18 tablas), sin migraciones.
- Solo se reinició gunicorn (el relay no cambió en esta entrada): las sesiones en curso no se cortaron. Servicios activos y `/salud/` ok.
- Descargas sirve Windows 0.8.3 (`05d7c91e…` x86 y `552c14bf…` x64), con hashes de lo descargado iguales a los locales.


## 057 · Claude · Conectar desde el chat (Windows 0.8.4)
Pedido del usuario: si la contraseña ya está escrita en la aplicación y se aprieta Conectar en el chat, que entre; si no estaba escrita y el cliente tiene contraseña, que la pida; si no tiene, recién ahí que espere a que el cliente acepte. Y que el chat se acople a la pestaña de esa conexión al apretar Conectar.
Decisiones del propietario: ninguna nueva. Diseño de Claude: el estado del acceso con contraseña solo se informa a técnicos verificados (sesión del panel en su app).
Cambios y archivos:
- Protocolo: PRECHAT op 7 DELIVERED (solo relay → quien abrió) con el campo 7 `access` (0 desconocido, 1 sin contraseña, 2 con contraseña); `kr_hardware.access_configured` → `acceso_configurado` en la señal. `motor/proto`, `kairos.h`, `messages.cpp`, `panel.cpp`, `relay/protocolo.py`, `relay/servidor.py`, `relay/basedatos.acceso_configurado`.
- Panel: `Equipo.acceso_configurado` (migración `dispositivos.0015_acceso_configurado`), API de señal y ficha («Acceso con contraseña»).
- Windows: `trabajador.cpp` informa el acceso; `chat_ui.inc` (`takeHomePassword`, `askConnectPassword`, estado «Entregado», Conectar oculta el chat y lo pasa a la pestaña, `restorePrechat`), `tabs.inc`, `dialogs.inc` (cuadro «Contraseña de acceso»). Versión 0.8.4 e historial.
- Pruebas: relay (`test_chat_settings.py`: aviso de entrega con y sin verificación), API (`acceso_configurado`), `test_panel.cpp`, `test_messages.cpp`.
Pruebas ejecutadas y resultado real: `probar-todo.ps1` → `TODO OK` (24 pasos). Panel `Ran 269 tests … OK`; Android `45 pruebas, 0 fallas` y `Ran 12 tests … OK`; los cuatro motores `100% tests passed, 0 tests failed out of 11`, compatibles con Vista y 7. La base de pruebas de PostgreSQL volvió a demorar unos 15 minutos en borrarse (archivos `pg_wal` bloqueados), sin fallas.
Límites, riesgos o pendientes:
- Sin probar con dos PC. El aviso del acceso depende de que el equipo del cliente tenga la 0.8.4 (informa en su señal cada 30 s) y de que el técnico tenga la sesión del panel iniciada.
Próximo paso: 0.8.5 (copiar y pegar archivos, confirmaciones de Kairos, contraseña guardada para equipos fuera de la cuenta).


Despliegue (pedido del propietario), en 8a48863:
- Respaldo `20270101-010431` (18 tablas). Migración `dispositivos.0015_acceso_configurado` aplicada.
- Se reiniciaron gunicorn y el relay (el relay cambió): las sesiones en curso se cortaron y las apps se reconectan solas. Servicios activos, `/salud/` ok y el 8443 sigue en firewalld.
- Descargas sirve Windows 0.8.4 (`e31936d7…` x86 y `e386df56…` x64), con hashes de lo descargado iguales a los locales.


## 058 · Claude (con ChatGPT/Codex) · Copiar y pegar archivos, confirmaciones y contraseña (Windows 0.8.5)
Pedido del usuario: copiar y pegar con el mouse o el teclado directo al equipo conectado, sin el gestor de archivos y sin tocar el gestor («funciona perfecto»); que la contraseña de acceso configurada aparezca en el panel; que la confirmación al cerrar la conexión tenga la esencia de Kairos; pulir «TU ID» en Recibir asistencia (mucha separación y tamaños distintos). Recordatorio del propietario: no romper nada que no se haya pedido cambiar.
Decisiones del propietario: ninguna nueva.
Cambios y archivos:
- Portapapeles de archivos (Codex, revisado e integrado por Claude): `clipfiles.h` (CF_HDROP y efecto copiar, listas con NUL, temporales por sesión), `clip_worker.inc` (copiador por sesión que reutiliza BEGIN/GET del gestor y reparte las respuestas sin mezclarlas con el gestor), cambios en `sesion.cpp/.h`, `sesion_ui.inc` (Ctrl+V con archivos, franja de progreso), `session_tools.inc`, `transfer.h`, `transfer_worker.inc`; protocolo en `kairos.h`, `messages.cpp`, `relay/protocolo.py`, `relay/servidor.py`, `PROTOCOLO.md`; pruebas en `test_control.cpp` (punta a punta con el relay simulado), `test_transfer.cpp`, `test_messages.cpp`, `relay/tests/test_herramientas.py`; vistas `057-copiando.png` y `057-listo.png`. Claude ajustó que soltar fuera de la pantalla remota no descarte los archivos.
- Confirmaciones (`KairosAsk` en `chat_ui.inc`; `tabs.inc`, `sesion_ui.inc`, `principal.cpp`, `dialogs.inc`) y vista `058-confirmar.png`.
- Contraseña: `Sesion.con_contrasena` (migración `relay.0007_sesion_con_contrasena`), `basedatos.crear_sesion`, `servidor._solicitud`, `api/views._device_password` y `api/tests/test_equipos.py` (`ProvenPasswordTests`). La causa: la app del técnico ya intentaba guardarla (`Not Found: /api/v1/equipos/clave` en el registro de la VPS) pero el equipo no era de su cuenta.
- Inicio (`home.inc`): grupo «TU ID» + número centrado, número hasta 50 unidades.
- Versión 0.8.5 e historial; documentación en `app_windows/README.md`, `docs/PANEL.md`, `GUIA-INTERFAZ.md` (057 y 058).
Pruebas ejecutadas y resultado real: `probar-todo.ps1` → `TODO OK` (24 pasos). Panel `Ran 281 tests … OK`; Android `45 pruebas, 0 fallas` y `Ran 12 tests … OK`; los cuatro motores `100% tests passed, 0 tests failed out of 11`, compatibles con Vista y 7 (incluye la prueba de punta a punta del portapapeles de archivos con el relay simulado). Vistas previas revisadas: confirmación, franja de copia e Inicio.
Límites, riesgos o pendientes:
- Sin probar con dos PC: el pegado real del Explorador (CF_HDROP) en ambos sentidos, el clic al soltar, foco al terminar, pestañas simultáneas, mezcla con 0.8.2/0.8.4 y Vista/7 reales.
- La contraseña de un equipo fuera de la cuenta se guarda, pero solo la ve en el panel quien tenga alcance sobre ese equipo y permiso de ver contraseñas.
- La primera corrida de `probar-todo` quedó cortada al cerrarse la sesión anterior (el panel y Android ya habían pasado) y PostgreSQL de desarrollo estaba apagado; se levantó de nuevo antes de la corrida final.
Próximo paso: el propietario prueba la 0.8.5 entre dos PC.


Despliegue (pedido del propietario), en ace742f:
- Respaldo `20270101-071223` (18 tablas). Migración `relay.0007_sesion_con_contrasena` aplicada.
- Se reiniciaron gunicorn y el relay: las sesiones en curso se cortaron y las apps se reconectan solas (3 equipos reconectados, sin errores en el registro). Servicios activos, `/salud/` ok, el 8443 responde con TLS 1.3 y sigue en firewalld. Los demás sitios de la VPS siguen respondiendo.
- Descargas sirve Windows 0.8.5 (`112386a0…` x86 y `c6d3b36c…` x64), con hashes de lo descargado iguales a los locales.


## 059 · Claude · Gemini y Copilot para trabajar en conjunto
Pedido del usuario: conectar Gemini y Copilot como Codex para trabajar en conjunto.
Decisiones del propietario: creó una clave de API de Gemini y la guardó como variable de su usuario (`GEMINI_API_KEY`); inició sesión en Copilot CLI con su cuenta de GitHub.
Cambios y archivos: Copilot CLI 1.0.128 instalado con npm (`@github/copilot`, publicado el 16/12/2026). `~/.gemini/settings.json` pasó de `oauth-personal` a `gemini-api-key` (copia en `settings.json.bak-kairos`), porque Google respondió que ese acceso «ya no es compatible con Gemini Code Assist para cuentas individuales». `docs/HERRAMIENTAS.md` (tabla de asistentes) y `AGENTS.md` (regla para las otras IA).
Pruebas ejecutadas y resultado real: `gemini --skip-trust -p "Respondé solamente con la palabra LISTO."` → `LISTO` (la primera llamada con la clave dio un error pasajero y la segunda respondió). `copilot.cmd -p ...` → «Your Copilot subscription does not include this feature · Required policies have not been enabled by your administrator». Solo documentación en el repositorio: no se corrió `probar-todo.ps1` (la última corrida, en la 058 y con el mismo código, dio `TODO OK`).
Límites, riesgos o pendientes:
- Copilot no responde: la cuenta `kairoscomerciales-hash` tiene Copilot Free y GitHub devuelve 403 «not authorized to use this Copilot feature» (se volvió a iniciar sesión y la política «Copilot CLI» figura habilitada). Hace falta un plan pago o una cuenta que lo tenga; decisión del propietario.
- La clave de Gemini se pegó en el chat: conviene reemplazarla por una nueva en Google AI Studio y volver a guardarla con el mismo comando.
- El Bash de Claude no ve la variable hasta reiniciar la app; se lee del registro del usuario y se pasa solo al proceso de Gemini.
Próximo paso: repartir la próxima tarea grande entre Codex y Gemini (y Copilot cuando esté habilitado), cada uno en su copia.

