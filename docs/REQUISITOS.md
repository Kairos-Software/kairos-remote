# Kairos Remote · Requisitos del propietario

Son obligatorios. Ninguna IA los cambia por su cuenta: si un requisito choca con la técnica, se documenta el conflicto y se pregunta al propietario. Las decisiones técnicas para cumplirlos están en [DECISION-TECNOLOGIA.md](DECISION-TECNOLOGIA.md).

## 1. Producto propio (decisión 013)

Kairos Remote es una aplicación de asistencia remota independiente, con ID, registro, protocolo y motor de conexión propios. KAIROS SOPORTE (fork de RustDesk + panel Django en soporte.grupokairosarg.com) solo ilustra necesidades. No se copia su código, textos, diseños, binarios, bases, claves ni identificadores. No se modifica y no se incluye en compilaciones.

## 2. Plataformas

| Sistema | Versiones | Arquitecturas |
|---|---|---|
| Windows | Vista SP2, 7 SP1, 8, 8.1, 10, 11 y posteriores | 32 bits (x86) y 64 bits (x64) |
| Android | 7.0 (API 24) y posteriores | armeabi-v7a, arm64-v8a y x86_64 |

- Un mismo instalador por arquitectura sirve para todas las versiones de Windows. No depende de runtimes que no existan en Vista, como .NET 4.8, WebView2 o la UCRT dinámica.
- Las cuatro direcciones de asistencia (Windows↔Windows, Windows↔Android, Android↔Windows y Android↔Android) son objetivos de prueba (ver VPS-Y-COMPATIBILIDAD.md).

## 3. Pantalla

- La aplicación ocupa toda la pantalla del dispositivo donde se ejecuta. En Windows abre maximizada y permite pantalla completa en la sesión remota. En Android usa toda la pantalla en vertical y en horizontal.
- La interfaz se adapta a cualquier resolución y escala: desde 800×600 en Vista hasta monitores 4K, y desde teléfonos pequeños hasta tabletas. Es consciente del DPI: DPI del sistema en Vista y 7, y DPI por monitor en Windows 10 y 11 cuando exista.
- No se ocultan desbordes: el contenido se reorganiza. El diseño aprobado es la propuesta 4 (`diseno_kairos_remote/Ventanas/4.html`), con fondo azul y acentos cian.

## 4. Alta automática de dispositivos

1. Al instalar y abrir la aplicación por primera vez, el dispositivo se registra solo en el servicio central de Kairos, sin intervención de un técnico.
2. El servicio reserva su ID público de 9 cifras de forma atómica, sin reutilizar números dados de baja.
3. El dispositivo aparece enseguida en el panel web con su ID, nombre del equipo, sistema operativo, arquitectura, versión de Kairos, estado (en línea o sin conexión), última señal y cliente "Sin asignar".
4. Estar registrado o conocer un ID **no da acceso**. Toda sesión requiere la aceptación explícita del receptor, salvo un acceso no atendido que se configure a futuro con controles aprobados por el propietario.
5. Si el servicio no responde, la aplicación lo indica ("Sin conexión") y no inventa un ID.

## 5. Panel web de administración

**Dirección:** `https://kairosremote.grupokairosarg.com`. Es independiente de soporte.grupokairosarg.com, que no se toca.

El panel administra todo lo que usa la aplicación. Funciones requeridas (tomadas como requisito funcional del panel de referencia, sin copiar su código):

| Sección | Función |
|---|---|
| Ingreso | Usuario y contraseña, cierre de sesión y acceso solo para personal autorizado |
| Equipos | Contadores de registrados, en línea y sin cliente. Búsqueda por cliente, alias, nombre de equipo o ID. Filtros por cliente y estado (todos, en línea, sin conexión, sin cliente). Tabla con equipo y SO, cliente, ID, estado y última señal. Ficha con datos técnicos, alias, cliente asignado e historial |
| Clientes | Alta, edición y asignación de equipos |
| Sesiones e historial | Quién se conectó a qué equipo, cuándo, permisos concedidos, aceptación o rechazo y fin |
| Versiones de la app | Publicar instaladores firmados por plataforma y arquitectura, con canales piloto y estable. Retirar versiones. Las actualizaciones nunca se aplican durante una sesión |
| Descargas | Página pública con Windows 32 y 64 bits, Android y SHA-256 de cada archivo |
| Configuración | Direcciones del servicio, huella de la clave del servidor y parámetros de los clientes |
| Usuarios y permisos | Cuentas de técnicos y administradores, separadas de la identidad de los dispositivos |
| Roles | Permisos por rol con excepciones individuales, verificados en cada operación del servidor |
| Auditoría | Registro de accesos sensibles |

La aplicación y el panel muestran la misma información sobre equipos, favoritos, historial y permisos. Iniciar una asistencia desde el navegador queda para evaluar más adelante, porque requiere un cliente web propio.

## 6. Seguridad

- Transporte TLS 1.3 con la clave pública del servidor fijada en la aplicación.
- Aceptación explícita y permisos concretos por sesión (ver, controlar, portapapeles, archivos, audio). El indicador de sesión es visible y el receptor puede finalizar en cualquier momento.
- No se guardan secretos en el repositorio. Las contraseñas del panel usan el hash de Django. Hay auditoría de lecturas sensibles.
- Actualizaciones firmadas, con verificación de integridad y bloqueo de retrocesos.

## 7. Servidor

- **VPS del propietario:** Hostinger KVM 1 (1 vCPU, 4 GB, Ubuntu 24.04). Ver VPS-Y-COMPATIBILIDAD.md.
- **Stack:** Django + PostgreSQL (panel y API), relay propio, Nginx y systemd, sin Docker.
- No se despliega ni se toca la VPS sin pedido explícito del propietario. Las pruebas son locales o en un entorno de pruebas separado.

## 8. Trabajo entre Claude y ChatGPT

El proyecto se desarrolla alternando Claude y ChatGPT/Codex. Cualquiera de las dos debe poder retomar donde quedó la otra. Las reglas están en [AGENTS.md](../AGENTS.md) y las herramientas en [HERRAMIENTAS.md](HERRAMIENTAS.md).

## Decisión 024 · Separación de funciones

Mantener los ajustes locales en la aplicación instalada. Al ejecutarse, registrar automáticamente el equipo y su ficha técnica en el panel independiente. Administrar allí clientes, asignaciones, configuración del servidor y descargas.

## Decisión 025 · Actualización administrada
El administrador debe poder subir versiones al panel. En instalaciones gestionadas con la política automática habilitada, buscar y aplicar versiones válidas con Internet mientras la aplicación esté abierta, también en segundo plano, sin pedir confirmación en cada versión. Conservar el ID y los ajustes. No interrumpir asistencias.
