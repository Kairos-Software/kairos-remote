# Kairos Remote · Plan de desarrollo propio

**Decisión vigente del propietario** · Integrar ideas funcionales en un producto independiente. Consultar CLAUDE.md antes de continuar. Ninguna referencia de la columna Origen es una dependencia ni una instrucción de importación.

Objetivo: conservar el inicio de la propuesta 4 y reunir el registro de dispositivos, la asistencia y la gestión de técnicos sin mezclar las tres tareas en una sola ventana. Este archivo es el índice para programar por partes. La aprobación del diseño no implica aprobar cada función de la referencia.

## Qué verá cada persona

- **Quien recibe asistencia** ve código fijo, invitación temporal, estado, quién solicita acceso y permisos. Puede rechazar, aceptar o finalizar. Si no hay registro central, indicar «Registro local».
- **Quien da asistencia** conserva Dar asistencia, recientes y favoritos. Añadir buscador por alias o código, ficha de equipo y pestañas de sesiones. Reservar la barra de herramientas para la sesión.
- **Quien administra** trabaja en un panel web independiente con clientes, equipos, usuarios, permisos, auditoría, estado del servidor y versiones. No mostrar claves ni acciones administrativas en Inicio.
- **En Android** apilar tarjetas y mantener accesible Finalizar. Distinguir visualización de control según las capacidades del dispositivo.

## Inventario cruzado

Origen **Panel** o **Cliente** significa que se encontró implementación en Kairos Soporte. **Motor** indica componentes de RustDesk que pueden depender de plataforma, compilación o permisos. **Capturas** describe propuestas a partir de las 23 imágenes. **Infra** indica archivos de operación. Nada en esas cinco categorías acredita funcionamiento en Kairos Remote. La columna Actual describe la demo nueva.

| Parte | Función que se reúne | Origen | Actual | Destino y criterio de aceptación |
|---|---|---|---|---|
| 01 | Código permanente, UUID y estado de registro | Panel + Cliente | **Django:** alta automática `POST /api/v1/enroll` idempotente, ID atómico, colisiones y bajas sin reutilización, probada con concurrencia real (entrada 021). **App Win32:** se registra sola, guarda el token con DPAPI y conserva el ID (entrada 022) | Registro central. Dos altas simultáneas de una misma instalación devuelven el mismo código. |
| 01 | Resolver el ID público de Kairos contra su registro propio | Kairos Remote | Resolución interna probada en PostgreSQL | Una instalación activa por código. No existe mapeo con identificadores de terceros. |
| 02 | Usuarios técnicos, ingreso, salida y administración | Panel | Ingreso, salida, alta, edición y eliminación con confirmación. «Mi cuenta» permite editar datos personales y contraseña (049) | Panel. Separar la cuenta de quien opera de la identidad del dispositivo. |
| 02 | Roles y excepciones individuales | Panel | Alta, edición, permisos y secciones por rol. La eliminación protege el acceso propio a Usuarios y Roles (049) | Verificar permisos en cada operación del servidor, incluso sin interfaz. |
| 02 | Clientes, asignación, alias y equipos sin cliente | Panel + Capturas | Alta y edición de clientes. Eliminación de clientes y equipos desde la edición y por lote. Cuenta asignable por ficha o lote sin cambiar la sesión en la app (049) | Ficha. Editar el alias conserva el código y el historial. |
| 02 | Inventario de SO, nombre de equipo, CPU, memoria y versiones de producto y motor | Panel | La app de Windows informa nombre del equipo, versión de Windows, arquitectura del sistema y versión de la app (entrada 022); después CPU, memoria, discos y usuarios (032). Entrada 054: número de serie y de parte (SMBIOS), Microsoft Office e inicio con el sistema (Windows 0.8.1, Android 0.5.1) | Ficha técnica. Actualizar datos técnicos sin pisar campos manuales. Minimizar información personal. |
| 02 | Presencia, última actividad y versión de inventario | Panel | `POST /api/v1/heartbeat`; en línea si hubo señal en los últimos 60 s (entrada 021) | Pasar a desconectado tras vencer el plazo. No confundir presencia con sesión activa. |
| 02 | Búsqueda y filtros por cliente, estado, sin asignar y contadores | Panel | Hecho en Equipos, con pruebas (entrada 021) | Panel. Comprobar filtros combinados y listas vacías. |
| 03 | Recibir, copiar ID, dar asistencia, validar destino y avisar errores | Cliente | App Win32: muestra el ID real del panel y el estado de conexión, y copia el ID por botón o Ctrl+C. F2 abre Ajustes nativos (024). Dos tarjetas y menú nativo. Validación local del destino (025) | Mantener las tarjetas y errores claros para código propio, inválido o desconectado. |
| 03 | Agenda, grupos, favoritos, recientes, invitaciones, lista o tarjetas | Motor + Capturas | Favoritos y recientes locales, invitación simulada | Guardar por identidad interna. Separar los ejemplos de datos reales. |
| 03 | Ficha de identidad, buscador de ajustes, ayuda y accesos rápidos | Capturas | Ayuda y diez categorías | Buscar por función y llegar al ajuste en un paso. |
| 03 | Idioma, apariencia, inicio, bandeja, avisos y versión | Cliente + Capturas | Apariencia local, integración simulada | Verificar idioma completo, cierre y reapertura antes de ofrecer inicio automático. |
| 04 | Servidores de encuentro, retransmisión y API, perfiles y QR Android | Panel + Infra | Selección simulada | Panel. Validar configuración y QR de prueba sin exponer secretos. |
| 06 | Equipos de la cuenta y actualización | Panel + Cliente | Entrada 042: «Mis equipos» en Windows (estado, ID, copiar, doble clic para conectar, contraseña de la ficha, batería y tiempo en línea) con `/api/v1/equipos`; un `.exe` más nuevo actualiza la copia instalada aunque esté abierta. Android 0.5.0 incluye Mis equipos, alta explícita por ID, consulta y descarga del APK verificado cada 6 h y a pedido (050). Entrada 054: Windows y Android buscan cada 6 h solo sin sesión; Android instala con `PackageInstaller` (sin preguntar desde Android 12 cuando la app es la instaladora); «Buscar actualizaciones» en la bandeja de Windows; historial de versiones en Acerca de; la contraseña de acceso configurada en el equipo se guarda cifrada en el panel | Probar en teléfonos la cuenta, los permisos y el instalador. |
| 04 | Conexión directa, retransmisión y reconexión | Motor | Relay propio en Python (`relay/`, entrada 031) con TLS 1.3; la app mantiene la conexión con PING y se reconecta sola con espera creciente. Sin conexión directa todavía | Probar ambas rutas en laboratorio, identificar la ruta real y manejar cortes. |
| 04 | Permisos de sesión, aceptación, bloqueo de solicitudes y desconexión | Cliente + Capturas | App Win32: aviso flotante Aceptar, Solo ver o Rechazar con el ID verificado por el relay, barra roja con Finalizar, vencimiento a los 60 s (entradas 031 y 037). Acceso sin confirmación con contraseña configurada en el equipo, bloqueo de 10 min tras 5 fallos (037) | Receptor aprueba permisos concretos, conserva indicador visible y puede revocarlos. |
| 04 | Historial por sesión, inicio, autorización, fin, eventos repetidos y desordenados | Panel | Modelo `Sesion` y pantalla Sesiones (entrada 031). Un identificador repetido no duplica ni pisa otra sesión | Auditoría. Un reintento no duplica una sesión. Separar rechazo de conexión aceptada. |
| 05 | Primer escritorio compartido | Motor | Windows a Windows «solo ver» vía relay: captura GDI, VP8 a 10 cuadros por segundo y visor maximizado (entrada 031). Probado en una sola PC con dos instancias | Windows a Windows, primero solo ver. Cerrar en cualquiera de los extremos detiene la transmisión. |
| 05 | Teclado, ratón, cursor, atajos, escala, resolución, calidad, FPS y multimonitor | Motor + Capturas | Control con mouse y teclado (SendInput), hasta 30 cuadros por segundo a 4000 kbps (entradas 037 y 039). Desde la entrada 041, entre apps 0.5.0: el puntero viaja aparte (CURSOR) y el técnico ve su propio puntero con la forma del remoto; acuse acumulativo y ventana de 2 a 8 cuadros (044, 048 y 050); ajuste automático de la tasa de bits; relay con cola de 768 KiB. Con apps anteriores se usa el modo de antes (puntero dentro de la imagen). Android controla con toques y teclado, confirma al presentar y muestra cursor, resolución, Mbps y FPS. Windows 0.7.0 (052) permite elegir monitor o escritorio completo, con cursor y control relativos. Sin probar entre dos PC | Barra de sesión. Probar permiso de control por separado y cambio de monitor. |
| 05 | Privacidad, bloqueo y cierre de Windows | Cliente + Relay | Windows 0.7.0 (052) negocia las acciones con permiso de control. Privacidad requiere Windows 10 2004 o posterior y se cancela tras 5 s sin datos del técnico | Probar con dos PC, corte de red, Ctrl+Alt+Supr y documentos sin guardar de prueba. |
| 05 | Pestañas, chat y notificaciones | Motor + Capturas | Windows 0.8.0 (053) integra visores en pestañas y admite sesiones simultáneas como técnico y asistido. Conserva la nota de 051. En 055 B suma chat Nébula por sesión y previo por ID, con recordatorio, y consulta de ajustes remotos con edición de nombre, pantalla y apariencia | Cada mensaje, permiso y cierre corresponde a su propia sesión. |
| 06 | Sonido, micrófono y dispositivos de audio | Motor + Capturas | Tonos y simulación | Probar silencio, cambio de salida y micrófono desactivado inicialmente. |
| 06 | Portapapeles, gestor de archivos y transferencias | Motor + Capturas | Portapapeles de texto en los dos sentidos con permiso propio (entrada 037). Windows 0.6.0 (051) transfiere archivos y carpetas por relay con permiso propio, SHA-256, progreso y cancelación. Windows suma el gestor de dos paneles (055) y la copia directa por portapapeles en ambos sentidos y por arrastre al visor (057) | Permisos separados, destino, progreso, cancelación y comprobación de integridad. |
| 06 | Capturas, grabación, rutas y marco visible | Motor + Capturas | Falta | Consentimiento y aviso persistente. Permitir detener. |
| 06 | Impresión remota | Motor + Capturas | Falta | Confirmar destino y poder rechazar el trabajo. |
| 07 | Android y compatibilidad entre plataformas | Panel + Motor | Android 10+ ve y controla PC (entrada 037) y es controlado desde PC o Android: MediaProjection + VP8 MediaCodec, accesibilidad para toques y teclado, Ajustes propios (entrada 038). Espera activa por omisión al cerrar, con Abrir y Salir (050). Probado contra el relay en la JVM; falta en teléfono | Completar las cuatro direcciones de VPS-Y-COMPATIBILIDAD.md con dispositivos reales. |
| 08 | Instalador de marca, ejecutable de pruebas, iconos, versiones y bandeja | Cliente | Lanzador CMD | Instalar y desinstalar en máquina de prueba sin tocar el perfil de producción. |
| 08 | Descarga verificada de paquetes propios por plataforma | Panel | Falta | Publicar solo builds propios verificados en cada plataforma. Rechazar archivos alterados. |
| 08 | Publicación, retirada, manifiesto firmado, fuentes y canales piloto y estable | Panel + Cliente | Catálogo ficticio | Probar firma, integridad, vigencia, canal y bloqueo de retrocesos. No actualizar durante una sesión. |
| 08 | Salud del servicio, límites de solicitudes, copias, restauración y despliegue | Infra + Panel | Falta | Probar restauración en entorno aislado, incluidos números retirados, antes de producción. |

## Decisión cerrada · Identidad Kairos

El identificador público de nueve cifras pertenece a Kairos Remote. El UUID interno identifica la instalación. El registro central será la única autoridad para reservar códigos. Las invitaciones serán temporales y las sesiones tendrán identificadores independientes. Conocer un número no autoriza acceso. No importar equipos, claves, cuentas ni historiales del ejemplo.

### Primera entrega propuesta · 01

1. Mantener archivo/registro_laboratorio/registry.py y sus pruebas como referencia de comportamiento. Preparar un registro central PostgreSQL de pruebas con alta autenticada e idempotente, restricciones únicas y baja lógica. No copiar claves, bases ni perfiles del proyecto anterior.
2. Probar dos instalaciones independientes, altas simultáneas, conflicto de código forzado, reapertura, baja y pérdida del servicio. Una baja conserva la reserva. Una caída no inventa otro número.
3. Mostrar en Inicio «Local», «Registrado» o «Sin conexión» según evidencia real. Mantener el consentimiento para cualquier solicitud. El código recibido por fragmento URL en la demo no acredita identidad.
4. Antes de migrar favoritos, resolver los registros existentes por identidad verificada. Si dos registros locales reclaman el mismo código, detener esa asociación y pedir revisión. No fusionar historiales automáticamente.

### Decisiones pendientes

- Desarrollar el motor y la lógica de sesión de Kairos de forma independiente. Stack propuesto en DECISION-TECNOLOGIA.md (entrada 015): núcleo C++17, WPF .NET Framework 4.8, Kotlin, TLS 1.3 con Mbed TLS y VP8. Aprobado por el propietario (entrada 016). Windows 7 SP1 y Android 7 son obligatorios y se validan por separado.
- La referencia guarda accesos cifrados con permisos separados y registro de lecturas. No migrar contraseñas ni habilitar acceso no atendido por defecto. Definir necesidad y controles antes de considerar esa función.
- El motor incluye páginas de cámara, terminal y redirección de puertos. Las capturas también sugieren proxy, Wake-on-LAN, descubrimiento, cuenta, licencias, segundo factor e inactividad. Mantenerlos fuera de la primera entrega y decidir cada uno por separado.
- La demo propone Estable y Beta. Definir los canales propios sin depender de los del ejemplo. Separar firma del manifiesto y firma de editor.

## Archivo histórico de referencias funcionales

Rutas relativas a KAIROS SOPORTE/kairos-soporte-remoto. Revisión estática, sin ejecutar el proyecto anterior. Los nombres de pruebas indican cobertura prevista, no resultados obtenidos hoy.

| Área | Archivos para consultar |
|---|---|
| Cuentas y permisos | core/models.py, core/permisos.py, core/urls.py, sistema/urls.py |
| Fichas y filtros | areas/remoto/models.py, panel.py, forms.py y test_panel.py en la misma carpeta |
| Presencia, inventario y auditoría | areas/remoto/urls.py, views.py, tests.py, crypto.py |
| Descargas, QR y versiones | areas/remoto/configuration.py, releases.py, client_releases.py, release_views.py, test_client_releases.py |
| Interfaz del ejemplo | design/nova.md y clients/windows/rustdesk/KAIROS-CHANGES.md |
| Sesión y componentes | clients/windows/rustdesk/flutter/lib/desktop/pages, desktop/widgets/remote_toolbar.dart y models dentro de flutter/lib |
| Paquetes y operación | clients/windows/compilar-version.ps1, rustdesk/src/kairos/updates.rs dentro de clients/windows, deploy/backup.py, deploy/VALIDACION-LOCAL.md, areas/remoto/health.py |

Consultar también diseno_kairos_remote/GUIA-INTERFAZ.md, archivo/registro_laboratorio/README.md y VPS-Y-COMPATIBILIDAD.md en la raíz nueva. Al cerrar cada parte, registrar pruebas y pendientes en CONTINUIDAD.md y actualizar la columna Actual.

## Avance 024 · Administración

- Clientes permite altas y edición. Equipos recibe altas automáticas y muestra CPU, RAM, estado y última señal en la ficha.
- Configuración controla contacto, intervalo de señal y descargas públicas (inicialmente desactivadas). Revisar el permiso change_serverconfig en grupos preexistentes. Usuarios y grupos se gestionan en /admin/.
- Versiones resume las instalaciones. Para reconstruir los ZIP locales tras compilar ambas arquitecturas, ejecutar python scripts/empaquetar_prueba.py desde la raíz. Extraer y usar Iniciar.cmd en la misma PC. Los ZIP apuntan a localhost y son exclusivos del laboratorio.
- Ver [la prueba en Windows](../app_windows/README.md).

## 025 · Distribución

Carga privada y eliminación confirmada de borradores ZIP y APK en Versiones (049). La publicación firmada sigue pendiente. Ver docs/PANEL.md.

## 026 · Pruebas multiplataforma
Android Kotlin 0.1.0 con alta y señal en primer plano programadas, sin validar en dispositivo. El panel permite descargar el APK de prueba y guardar borradores APK. Administración integrada visualmente. Windows muestra la vigencia de cada opción. Piloto en despliegue/README.md.
