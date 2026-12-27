# Etapa 01 · Registro central Kairos Remote

## Dos entornos separados
Desde la raíz, Kairos Registro Central.cmd inicia PostgreSQL de laboratorio, consulta el registro por HTTP local, apaga los procesos del registro y abre la demo maximizada en Edge con el ID recibido. El distintivo ID de laboratorio es una vista del último resultado, no un indicador de presencia. Si falla el registro, el lanzador no abre una sesión ni inventa un ID. Kairos Remote.cmd sigue usando SQLite. Ambos entornos tienen números independientes. No migrar favoritos por coincidencia numérica.

## Reproducir en Windows x64
Ya preparado en esta PC. En otra máquina de desarrollo, desde archivo/registro_laboratorio/Central en PowerShell, con Node 26 y npm:
    
    npm.cmd ci --ignore-scripts
    npm.cmd install --prefix "$env:LOCALAPPDATA/KairosRemote/lab" --ignore-scripts --no-audit --no-fund @embedded-postgres/windows-x64@17.12.0-beta.19
    npm.cmd test
    node run.mjs --check

No ejecutar pruebas y lanzador a la vez. PostgreSQL 17.12 de prueba escucha solo en 127.0.0.1:55439 y la API en un puerto efímero local. Si se interrumpe el proceso, revisar postgres.log y el estado del clúster propio antes de reiniciar. No borrar archivos ni detener servicios ajenos. Prueba de integración crea y elimina su base test_ aleatoria aislada. No apuntar estas herramientas a producción.

## Datos y contrato
- lab.mjs administra el clúster aislado en %LOCALAPPDATA%/KairosRemote/lab/data. Fuera del repositorio se guardan admin.secret y device.secret en archivos locales de prueba. No compartir, subir ni copiar en clientes. Respaldar el registro y proteger las credenciales. Perder o clonar device.secret cambia o duplica la identidad del perfil. No es identificación física.
- schema.sql crea kairos.installations (UUID y resumen del token), reservations (una fila por UUID y código único de 9 dígitos) y active_devices (resolución interna). Desactivar mediante disabled_at conserva la reserva. No truncar ni reciclar. Los tres ejemplos quedan excluidos.
- registry.mjs separa aprovisionamiento administrativo y reserva. POST /v1/device usa Bearer de instalación ya aprovisionada, sin cuerpo. Respuesta 200 con code. 401 formato, 403 desconocido o desactivado, 503 indisponibilidad. Bloqueo por instalación, inserción atómica y hasta 64 candidatos. resolveActive no se expone al público. El ID no autoriza acceso.
- client.mjs reintenta solo rechazo de conexión con espera limitada. run.mjs reúne administrador y cliente para este laboratorio. El fragmento #lab= es editable y meramente visual. Los códigos temporales continúan simulados.
- Dependencias de desarrollo en package-lock.json (pg 8.23.1) y binarios de laboratorio del paquete externo indicado arriba. No incluir el clúster ni los binarios de laboratorio en el producto.

## Próxima entrega para Claude
1. Separar administración, API permanente y cliente. Migraciones con rol propio y servicio con permisos mínimos. No distribuir las credenciales administrativas. El laboratorio utiliza un administrador local, HTTP de loopback y secretos en disco, no es un despliegue de producción.
2. Preparar entorno de pruebas independiente en VPS con HTTPS, gestión de altas autorizadas y recuperación, revocación de credenciales, almacén seguro por plataforma, límites, copias y restauración ensayada. No publicar PostgreSQL ni reutilizar datos del ejemplo.
3. Probar dos equipos reales, desconexión y coincidencias de IDs históricos antes de migrar. Mostrar estado verificado por el servicio. No confundir número con permiso, sesión o invitación.
